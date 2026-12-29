package com.remasterstudio.app

import android.Manifest
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.widget.Button
import android.widget.CheckBox
import android.widget.ProgressBar
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import java.util.Locale

class MainActivity : AppCompatActivity() {

    private var selectedUris: List<Uri> = emptyList()
    private lateinit var tvSelected: TextView
    private lateinit var tvStatus: TextView
    private lateinit var tvLog: TextView
    private lateinit var progressBar: ProgressBar
    private lateinit var btnStart: Button

    private val pickAudioLauncher = registerForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        if (uris.isNotEmpty()) {
            selectedUris = uris
            uris.forEach {
                try {
                    contentResolver.takePersistableUriPermission(it, Intent.FLAG_GRANT_READ_URI_PERMISSION)
                } catch (_: Exception) {}
            }
            val names = uris.joinToString("\n") { "• " + AudioProcessor.getFileName(this, it) }
            tvSelected.text = "${uris.size} canción(es) seleccionada(s):\n$names"
        }
    }

    private val notifPermLauncher = registerForActivityResult(ActivityResultContracts.RequestPermission()) { _ -> }

    private val progressReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            if (intent?.action != RemasterService.ACTION_PROGRESS) return
            val status = intent.getStringExtra(RemasterService.EXTRA_STATUS) ?: return
            val progress = intent.getIntExtra(RemasterService.EXTRA_PROGRESS, 0)
            val logLine = intent.getStringExtra(RemasterService.EXTRA_LOG) ?: ""
            val done = intent.getBooleanExtra(RemasterService.EXTRA_DONE, false)

            tvStatus.text = status
            progressBar.progress = progress
            if (logLine.isNotEmpty()) {
                tvLog.append("\n$logLine")
            }
            if (done) {
                btnStart.isEnabled = true
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        tvSelected = findViewById(R.id.tvSelectedFiles)
        tvStatus = findViewById(R.id.tvStatus)
        tvLog = findViewById(R.id.tvLog)
        progressBar = findViewById(R.id.progressBar)
        btnStart = findViewById(R.id.btnStart)

        val seekVocal = findViewById<SeekBar>(R.id.seekVocal)
        val tvVocalLbl = findViewById<TextView>(R.id.tvVocalLbl)
        val seekAir = findViewById<SeekBar>(R.id.seekAir)
        val tvAirLbl = findViewById<TextView>(R.id.tvAirLbl)
        val seekPunch = findViewById<SeekBar>(R.id.seekPunch)
        val tvPunchLbl = findViewById<TextView>(R.id.tvPunchLbl)
        val seekLufs = findViewById<SeekBar>(R.id.seekLufs)
        val tvLufsLbl = findViewById<TextView>(R.id.tvLufsLbl)

        fun vocalVal() = (seekVocal.progress - 20) * 0.1f
        fun airVal() = seekAir.progress * 0.1f
        fun punchVal() = 0.5f + seekPunch.progress * 0.1f
        fun lufsVal() = -14.0f + seekLufs.progress * 0.2f

        seekVocal.setOnSeekBarChangeListener(simpleSeek {
            val v = vocalVal()
            tvVocalLbl.text = String.format(Locale.US, "Presencia Vocal: %+.1f dB", v)
        })
        seekAir.setOnSeekBarChangeListener(simpleSeek {
            tvAirLbl.text = String.format(Locale.US, "Aire y Brillo (>10 kHz): %.1fx", airVal())
        })
        seekPunch.setOnSeekBarChangeListener(simpleSeek {
            tvPunchLbl.text = String.format(Locale.US, "Pegada (Batería/Bajo): %.1fx", punchVal())
        })
        seekLufs.setOnSeekBarChangeListener(simpleSeek {
            tvLufsLbl.text = String.format(Locale.US, "Volumen Maestro: %.1f LUFS", lufsVal())
        })

        findViewById<Button>(R.id.btnPickFiles).setOnClickListener {
            pickAudioLauncher.launch(arrayOf("audio/*"))
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                notifPermLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
            }
        }

        btnStart.setOnClickListener {
            if (selectedUris.isEmpty()) {
                Toast.makeText(this, "Primero elige al menos una canción", Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            val expStereo = findViewById<CheckBox>(R.id.chkStereo).isChecked
            val exp360 = findViewById<CheckBox>(R.id.chk360).isChecked
            if (!expStereo && !exp360) {
                Toast.makeText(this, "Marca al menos Estéreo o Audio 360°", Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }

            btnStart.isEnabled = false
            tvStatus.text = "Iniciando..."
            progressBar.progress = 0
            tvLog.text = "Iniciando motor C++ nativo..."

            val svcIntent = Intent(this, RemasterService::class.java).apply {
                putStringArrayListExtra(RemasterService.EXTRA_URIS, ArrayList(selectedUris.map { it.toString() }))
                putExtra("vocal", vocalVal())
                putExtra("air", airVal())
                putExtra("punch", punchVal())
                putExtra("lufs", lufsVal())
                putExtra("declip", findViewById<CheckBox>(R.id.chkDeclip).isChecked)
                putExtra("declick", findViewById<CheckBox>(R.id.chkDeclick).isChecked)
                putExtra("stereo", expStereo)
                putExtra("binaural", exp360)
            }
            ContextCompat.startForegroundService(this, svcIntent)
        }
    }

    override fun onStart() {
        super.onStart()
        val filter = IntentFilter(RemasterService.ACTION_PROGRESS)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            registerReceiver(progressReceiver, filter, RECEIVER_NOT_EXPORTED)
        } else {
            registerReceiver(progressReceiver, filter)
        }
    }

    override fun onStop() {
        super.onStop()
        unregisterReceiver(progressReceiver)
    }

    private fun simpleSeek(onChange: () -> Unit) = object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) = onChange()
        override fun onStartTrackingTouch(seekBar: SeekBar?) {}
        override fun onStopTrackingTouch(seekBar: SeekBar?) {}
    }
}
