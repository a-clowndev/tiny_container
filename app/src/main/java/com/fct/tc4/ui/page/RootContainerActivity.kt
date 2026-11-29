// SPDX-License-Identifier: GPL-3.0-or-later
package com.fct.tc4.ui.page

import android.content.Context
import android.os.Bundle
import android.os.Process
import android.view.inputmethod.InputMethodManager
import androidx.appcompat.app.AppCompatActivity
import com.fct.tc4.R
import com.fct.tc4.databinding.Tc4ActivityRootContainerBinding
import com.fct.tc4.ui.misc.Global
import com.gaurav.avnc.ui.vnc.createVncIntent
import com.gaurav.avnc.vnc.VncUri
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import com.offsec.nhterm.backend.TerminalSession
import com.offsec.nhterm.frontend.session.terminal.BasicViewClient
import java.io.File

/** Private terminal. Deliberately never uses Global.newSession/sendCommand or YAML startup. */
class RootContainerActivity : AppCompatActivity() {
    companion object {
        const val EXTRA_CODE = "root_container_code"
        var active = false
            private set
        private val codePattern = Regex("[A-Za-z0-9][A-Za-z0-9_-]{0,63}")
        private val reserved = setOf("files", "cache", "code_cache", "shared_prefs", "databases", "no_backup")
        private fun quote(value: String): String = "'" + value.replace("'", "'\\''") + "'"
    }

    private lateinit var binding: Tc4ActivityRootContainerBinding
    private lateinit var code: String
    private var ownsActivity = false
    private var session: TerminalSession? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = Tc4ActivityRootContainerBinding.inflate(layoutInflater)
        setContentView(binding.root)
        title = getString(R.string.tc4_root_app_name)
        val selected = intent.getStringExtra(EXTRA_CODE)
        if (active || selected == null || !codePattern.matches(selected) ||
            selected in reserved || selected !in Global.installedContainers ||
            Process.myUid() !in 10000..19999) {
            binding.rootStatus.setText(R.string.tc4_root_invalid)
            binding.rootCheck.isEnabled = false
            binding.rootStart.isEnabled = false
            binding.rootStop.isEnabled = false
            binding.rootVnc.isEnabled = false
            return
        }
        code = selected
        active = true
        ownsActivity = true
        binding.rootStatus.text = getString(R.string.tc4_root_ready, code)
        binding.terminalView.setTextSize(Global.terminalFontSize)
        binding.extraKeys.attachTerminalView(binding.terminalView)
        binding.terminalView.setTerminalViewClient(object : BasicViewClient(binding.terminalView) {
            override fun readControlKey() = binding.extraKeys.readControlButton()
            override fun readAltKey() = binding.extraKeys.readAltButton()
            override fun readShiftKey() = binding.extraKeys.readShiftButton()
            override fun readFnKey() = binding.extraKeys.readFnButton()
        })
        binding.extraKeys.onToggleIme = {
            val imm = getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
            imm.toggleSoftInput(0, 0)
        }
        binding.rootCheck.setOnClickListener { confirm("check") }
        binding.rootStart.setOnClickListener { confirm("shell") }
        binding.rootStop.setOnClickListener {
            binding.rootStop.isEnabled = false
            session?.finishIfRunning()
        }
        binding.rootVnc.setOnClickListener {
            MaterialAlertDialogBuilder(this)
                .setMessage(R.string.tc4_root_vnc_help)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.tc4_root_connect) { _, _ ->
                    val profile = VncUri("vnc://127.0.0.1:5906").toServerProfile()
                    startActivity(createVncIntent(this, profile))
                }.show()
        }
        setRunning(false)
    }

    private fun setRunning(running: Boolean) {
        binding.rootCheck.isEnabled = !running
        binding.rootStart.isEnabled = !running
        binding.rootStop.isEnabled = running
        binding.rootVnc.isEnabled = running
    }

    private fun confirm(action: String) {
        if (session != null || !ownsActivity) return
        MaterialAlertDialogBuilder(this)
            .setTitle(R.string.tc4_root_confirm)
            .setMessage(R.string.tc4_root_warning)
            .setNegativeButton(android.R.string.cancel, null)
            .setPositiveButton(android.R.string.ok) { _, _ -> launch(action) }
            .show()
    }

    private fun launch(action: String) {
        if (session != null || !ownsActivity) return
        val su = listOf("/system/bin/su", "/system/xbin/su", "/sbin/su")
            .firstOrNull { File(it).canExecute() }
        val helper = File(applicationInfo.nativeLibraryDir, "libtcroot.so")
        if (su == null || !helper.canExecute()) {
            binding.rootStatus.setText(R.string.tc4_root_missing)
            return
        }
        val cmd = "exec ${quote(helper.absolutePath)} $action ${quote(code)} ${Process.myUid()}"
        val callback = object : TerminalSession.SessionChangedCallback {
            override fun onTextChanged(changedSession: TerminalSession?) {
                if (!isDestroyed) binding.terminalView.onScreenUpdated()
            }
            override fun onColorsChanged(session: TerminalSession?) {
                if (!isDestroyed) binding.terminalView.onScreenUpdated()
            }
            override fun onTitleChanged(changedSession: TerminalSession?) {}
            override fun onClipboardText(session: TerminalSession?, text: String?) {}
            override fun onBell(session: TerminalSession?) {}
            override fun onSessionFinished(finishedSession: TerminalSession?) {
                if (isDestroyed || session !== finishedSession) return
                session = null
                binding.rootStatus.text = getString(R.string.tc4_root_exit, finishedSession?.exitStatus ?: -1)
                binding.terminalView.onScreenUpdated()
                setRunning(false)
            }
        }
        // A new private PTY, never connected to external shortcuts or the PRoot terminal.
        val created = TerminalSession("/system/bin/sh", dataDir.absolutePath, null, null, callback)
        session = created
        setRunning(true)
        binding.rootVnc.isEnabled = action == "shell"
        binding.rootStatus.setText(R.string.tc4_root_running)
        created.updateSize(80, 24)
        binding.terminalView.attachSession(created)
        val line = "exec ${quote(su)} -c ${quote(cmd)}\n".toByteArray(Charsets.UTF_8)
        created.write(line, 0, line.size)
        binding.terminalView.requestFocus()
    }

    override fun onDestroy() {
        session?.finishIfRunning()
        session = null
        if (ownsActivity) active = false
        super.onDestroy()
    }
}
