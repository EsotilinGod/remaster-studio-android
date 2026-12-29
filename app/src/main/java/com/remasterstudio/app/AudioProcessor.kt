package com.remasterstudio.app

import android.content.ContentValues
import android.content.Context
import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.roundToInt

data class RemasterParams(
    val vocalBoostDb: Float,
    val airAmount: Float,
    val punchAmount: Float,
    val targetLufs: Float,
    val doDeclip: Boolean,
    val doDeclick: Boolean,
    val exportStereo: Boolean,
    val export360: Boolean
)

object AudioProcessor {

    fun getFileName(context: Context, uri: Uri): String {
        var name = "audio"
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) name = c.getString(idx) ?: name
            }
        }
        return name.substringBeforeLast('.')
    }

    private fun writeWavHeader(out: FileOutputStream, sampleRate: Int, channels: Int, bitsPerSample: Int) {
        val byteRate = sampleRate * channels * (bitsPerSample / 8)
        val blockAlign = channels * (bitsPerSample / 8)
        val bb = ByteBuffer.allocate(44).order(ByteOrder.LITTLE_ENDIAN)
        bb.put("RIFF".toByteArray())
        bb.putInt(0) // placeholder
        bb.put("WAVE".toByteArray())
        bb.put("fmt ".toByteArray())
        bb.putInt(16)
        bb.putShort(1.toShort()) // PCM
        bb.putShort(channels.toShort())
        bb.putShort(sampleRate)
        bb.putInt(byteRate)
        bb.putShort(blockAlign.toShort())
        bb.putShort(bitsPerSample.toShort())
        bb.put("data".toByteArray())
        bb.putInt(0) // placeholder
        out.write(bb.array())
    }

    private fun finalizeWavAndSaveToMusic(context: Context, tempWav: File, outFileName: String, dataBytes: Long) {
        RandomAccessFile(tempWav, "rw").use { raf ->
            val bb = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN)
            raf.seek(4)
            bb.putInt((36L + dataBytes).toInt())
            raf.write(bb.array())
            bb.clear()
            raf.seek(40)
            bb.putInt(dataBytes.toInt())
            raf.write(bb.array())
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.Audio.Media.DISPLAY_NAME, outFileName)
                put(MediaStore.Audio.Media.MIME_TYPE, "audio/wav")
                put(MediaStore.Audio.Media.RELATIVE_PATH, Environment.DIRECTORY_MUSIC + "/RemasterStudio")
                put(MediaStore.Audio.Media.IS_PENDING, 1)
            }
            val resolver = context.contentResolver
            val itemUri = resolver.insert(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, values)
                ?: throw IllegalStateException("No se pudo crear archivo en Música/RemasterStudio")
            resolver.openOutputStream(itemUri)?.use { os ->
                tempWav.inputStream().use { it.copyTo(os, 65536) }
            }
            values.clear()
            values.put(MediaStore.Audio.Media.IS_PENDING, 0)
            resolver.update(itemUri, values, null, null)
        } else {
            val dir = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_MUSIC), "RemasterStudio")
            dir.mkdirs()
            val dest = File(dir, outFileName)
            tempWav.copyTo(dest, overwrite = true)
        }
        tempWav.delete()
    }

    private fun write24BitSamples(out: FileOutputStream, data: FloatArray, offset: Int, frames: Int, byteBuf: ByteArray) {
        var bPos = 0
        val total = frames * 2
        for (i in 0 until total) {
            val s = data[offset + i].coerceIn(-1.0f, 1.0f)
            val v = (s * 8388607.0f).roundToInt().coerceIn(-8388608, 8388607)
            byteBuf[bPos++] = (v and 0xFF).toByte()
            byteBuf[bPos++] = ((v shr 8) and 0xFF).toByte()
            byteBuf[bPos++] = ((v shr 16) and 0xFF).toByte()
            if (bPos >= byteBuf.size - 3) {
                out.write(byteBuf, 0, bPos)
                bPos = 0
            }
        }
        if (bPos > 0) out.write(byteBuf, 0, bPos)
    }

    fun processSong(
        context: Context,
        uri: Uri,
        params: RemasterParams,
        onLog: (String) -> Unit
    ): List<String> {
        val baseName = getFileName(context, uri)
        val extractor = MediaExtractor()
        extractor.setDataSource(context, uri, null)

        var trackIdx = -1
        var format: MediaFormat? = null
        for (i in 0 until extractor.trackCount) {
            val f = extractor.getTrackFormat(i)
            val mime = f.getString(MediaFormat.KEY_MIME) ?: ""
            if (mime.startsWith("audio/")) {
                trackIdx = i
                format = f
                break
            }
        }
        if (trackIdx < 0 || format == null) {
            extractor.release()
            throw IllegalArgumentException("No se encontró pista de audio en $baseName")
        }
        extractor.selectTrack(trackIdx)

        val mime = format.getString(MediaFormat.KEY_MIME)!!
        var srIn = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
        var chIn = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
        var isFloatPcm = false
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N && format.containsKey(MediaFormat.KEY_PCM_ENCODING)) {
            isFloatPcm = format.getInteger(MediaFormat.KEY_PCM_ENCODING) == AudioFormat.ENCODING_PCM_FLOAT
        }
        val durationUs = if (format.containsKey(MediaFormat.KEY_DURATION)) format.getLong(MediaFormat.KEY_DURATION) else 0L
        val estChunks = if (durationUs > 0) ((durationUs / 15_000_000L) + 1).toInt() else 1

        onLog("Audio: $baseName (${srIn} Hz, ${chIn}ch)")

        val codec = MediaCodec.createDecoderByType(mime)
        codec.configure(format, null, null, 0)
        codec.start()

        val tempSt = if (params.exportStereo) File(context.cacheDir, "tmp_st.wav") else null
        val tempBi = if (params.export360) File(context.cacheDir, "tmp_360.wav") else null
        val fosSt = tempSt?.let { FileOutputStream(it).also { os -> writeWavHeader(os, 44100, 2, 24) } }
        val fosBi = tempBi?.let { FileOutputStream(it).also { os -> writeWavHeader(os, 44100, 2, 24) } }
        var bytesSt = 0L
        var bytesBi = 0L

        val chunkFrames = srIn * 15
        val chunkBuf = FloatArray(chunkFrames * 2)
        var chunkFill = 0
        var chunkIndex = 0
        val writeScratch = ByteArray(65536)

        fun flushChunk() {
            if (chunkFill <= 0) return
            chunkIndex++
            onLog("Procesando bloque $chunkIndex/~$estChunks...")
            val inputSlice = if (chunkFill == chunkFrames) chunkBuf else chunkBuf.copyOf(chunkFill * 2)
            val res = NativeDsp.processChunk(
                inputSlice, chunkFill, srIn,
                params.vocalBoostDb, params.airAmount, params.punchAmount, params.targetLufs,
                params.doDeclip, params.doDeclick, params.exportStereo, params.export360
            )
            val outFrames = res[0].toInt()
            var pos = 1
            if (params.exportStereo && fosSt != null) {
                write24BitSamples(fosSt, res, pos, outFrames, writeScratch)
                bytesSt += outFrames.toLong() * 6L
                pos += outFrames * 2
            }
            if (params.export360 && fosBi != null) {
                write24BitSamples(fosBi, res, pos, outFrames, writeScratch)
                bytesBi += outFrames.toLong() * 6L
            }
            chunkFill = 0
        }

        val info = MediaCodec.BufferInfo()
        var inputDone = false
        var outputDone = false

        try {
            while (!outputDone) {
                if (!inputDone) {
                    val inIdx = codec.dequeueInputBuffer(10_000)
                    if (inIdx >= 0) {
                        val ib = codec.getInputBuffer(inIdx)!!
                        val sampleSize = extractor.readSampleData(ib, 0)
                        if (sampleSize < 0) {
                            codec.queueInputBuffer(inIdx, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        } else {
                            codec.queueInputBuffer(inIdx, 0, sampleSize, extractor.sampleTime, 0)
                            extractor.advance()
                        }
                    }
                }

                val outIdx = codec.dequeueOutputBuffer(info, 10_000)
                if (outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                    val of = codec.outputFormat
                    srIn = of.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                    chIn = of.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N && of.containsKey(MediaFormat.KEY_PCM_ENCODING)) {
                        isFloatPcm = of.getInteger(MediaFormat.KEY_PCM_ENCODING) == AudioFormat.ENCODING_PCM_FLOAT
                    }
                } else if (outIdx >= 0) {
                    val ob = codec.getOutputBuffer(outIdx)
                    if (ob != null && info.size > 0) {
                        ob.position(info.offset)
                        ob.limit(info.offset + info.size)
                        ob.order(ByteOrder.LITTLE_ENDIAN)
                        if (isFloatPcm) {
                            val fb = ob.asFloatBuffer()
                            val nSamples = fb.remaining()
                            val frames = nSamples / chIn
                            for (f in 0 until frames) {
                                val l = fb.get()
                                val r = if (chIn > 1) fb.get() else l
                                for (extra in 2 until chIn) fb.get()
                                chunkBuf[chunkFill * 2] = l
                                chunkBuf[chunkFill * 2 + 1] = r
                                chunkFill++
                                if (chunkFill >= chunkFrames) flushChunk()
                            }
                        } else {
                            val sb = ob.asShortBuffer()
                            val nSamples = sb.remaining()
                            val frames = nSamples / chIn
                            for (f in 0 until frames) {
                                val l = sb.get() / 32768.0f
                                val r = if (chIn > 1) sb.get() / 32768.0f else l
                                for (extra in 2 until chIn) sb.get()
                                chunkBuf[chunkFill * 2] = l
                                chunkBuf[chunkFill * 2 + 1] = r
                                chunkFill++
                                if (chunkFill >= chunkFrames) flushChunk()
                            }
                        }
                    }
                    codec.releaseOutputBuffer(outIdx, false)
                    if ((info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                        outputDone = true
                    }
                }
            }
            flushChunk()
        } finally {
            fosSt?.close()
            fosBi?.close()
            codec.stop()
            codec.release()
            extractor.release()
        }

        val savedNames = mutableListOf<String>()
        if (tempSt != null && bytesSt > 0) {
            val outName = "$baseName (Remastered 24bit).wav"
            finalizeWavAndSaveToMusic(context, tempSt, outName, bytesSt)
            savedNames.add(outName)
        }
        if (tempBi != null && bytesBi > 0) {
            val outName = "$baseName (360 Binaural 24bit).wav"
            finalizeWavAndSaveToMusic(context, tempBi, outName, bytesBi)
            savedNames.add(outName)
        }
        return savedNames
    }
}
