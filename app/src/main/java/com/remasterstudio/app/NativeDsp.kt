package com.remasterstudio.app

object NativeDsp {
    init {
        System.loadLibrary("remasterdsp")
    }

    external fun processChunk(
        interleavedIn: FloatArray,
        numFrames: Int,
        sampleRateIn: Int,
        vocalBoostDb: Float,
        airAmount: Float,
        punchAmount: Float,
        targetLufs: Float,
        doDeclip: Boolean,
        doDeclick: Boolean,
        exportStereo: Boolean,
        export360: Boolean
    ): FloatArray
}
