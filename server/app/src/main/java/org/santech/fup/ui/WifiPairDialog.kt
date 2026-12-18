package org.santech.fup.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import com.google.mlkit.vision.barcode.common.Barcode
import com.google.mlkit.vision.codescanner.GmsBarcodeScannerOptions
import com.google.mlkit.vision.codescanner.GmsBarcodeScanning
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.santech.fup.FoundDesktop
import org.santech.fup.PairResult
import org.santech.fup.R
import org.santech.fup.Transport
import org.santech.fup.WifiPairClient

/** Pairs with the computer over the local network: search, pick (or type the address), enter the code. */
@Composable
fun WifiPairDialog(onDismiss: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var found by remember { mutableStateOf<List<FoundDesktop>>(emptyList()) }
    var searching by remember { mutableStateOf(true) }
    var scanTick by remember { mutableStateOf(0) }
    var address by remember { mutableStateOf("") }
    var code by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<Int?>(null) }

    LaunchedEffect(scanTick) {
        searching = true
        val result = withContext(Dispatchers.IO) { WifiPairClient.discover() }
        found = result
        if (address.isEmpty() && result.size == 1) address = result.first().host
        searching = false
    }

    AlertDialog(
        onDismissRequest = { if (!busy) onDismiss() },
        title = { Text(stringResource(R.string.wifi_title)) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(stringResource(R.string.wifi_explain), style = MaterialTheme.typography.bodyMedium)
                if (searching) {
                    Text(stringResource(R.string.wifi_searching), style = MaterialTheme.typography.labelMedium)
                    CircularProgressIndicator(Modifier.padding(4.dp))
                } else if (found.isEmpty()) {
                    Text(stringResource(R.string.wifi_none_found), style = MaterialTheme.typography.labelMedium)
                }
                found.forEach { d ->
                    OutlinedButton(onClick = { address = d.host }, modifier = Modifier.fillMaxWidth()) {
                        Text("${d.name.ifEmpty { "FUP" }} (${d.host})")
                    }
                }
                OutlinedTextField(
                    value = address,
                    placeholder = { Text("MacBook-Air.local") },
                    onValueChange = { address = it.filter { c -> c.isLetterOrDigit() || c == '.' || c == '-' }.take(63) },
                    label = { Text(stringResource(R.string.wifi_address)) },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri),
                    modifier = Modifier.fillMaxWidth()
                )
                OutlinedTextField(
                    value = code,
                    onValueChange = { code = it.filter { c -> c.isDigit() }.take(6) },
                    label = { Text(stringResource(R.string.wifi_code)) },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword),
                    modifier = Modifier.fillMaxWidth()
                )
                error?.let { Text(stringResource(it), color = MaterialTheme.colorScheme.error) }
                OutlinedButton(
                    enabled = !busy,
                    onClick = {
                        error = null
                        GmsBarcodeScanning.getClient(
                            context,
                            GmsBarcodeScannerOptions.Builder().setBarcodeFormats(Barcode.FORMAT_QR_CODE).build()
                        ).startScan().addOnSuccessListener { barcode ->
                            val raw = barcode.rawValue ?: return@addOnSuccessListener
                            busy = true
                            scope.launch {
                                val result = withContext(Dispatchers.IO) { WifiPairClient.pairFromQr(context, raw) }
                                busy = false
                                when (result) {
                                    PairResult.Ok -> onDismiss()
                                    PairResult.BadCode -> error = R.string.wifi_err_code
                                    PairResult.NoWindow -> error = R.string.wifi_err_window
                                    PairResult.Unreachable -> error = R.string.wifi_err_unreachable
                                    PairResult.Failed -> error = R.string.wifi_err_failed
                                }
                            }
                        }
                    },
                    modifier = Modifier.fillMaxWidth()
                ) { Text(stringResource(R.string.wifi_scan_qr)) }
                TextButton(onClick = { scanTick++ }, enabled = !searching && !busy) {
                    Text(stringResource(R.string.wifi_rescan))
                }
                if (Transport.isWifi) {
                    TextButton(onClick = { WifiPairClient.forget(); onDismiss() }) {
                        Text(stringResource(R.string.wifi_forget))
                    }
                }
            }
        },
        confirmButton = {
            TextButton(
                enabled = !busy && Transport.isValidHost(address) && code.length == 6,
                onClick = {
                    busy = true
                    error = null
                    val port = found.firstOrNull { it.host == address }?.port ?: 44333
                    scope.launch {
                        val result = withContext(Dispatchers.IO) { WifiPairClient.pair(context, address, port, code) }
                        busy = false
                        when (result) {
                            PairResult.Ok -> onDismiss()
                            PairResult.BadCode -> error = R.string.wifi_err_code
                            PairResult.NoWindow -> error = R.string.wifi_err_window
                            PairResult.Unreachable -> error = R.string.wifi_err_unreachable
                            PairResult.Failed -> error = R.string.wifi_err_failed
                        }
                    }
                }
            ) { Text(stringResource(R.string.wifi_pair)) }
        },
        dismissButton = {
            TextButton(onClick = onDismiss, enabled = !busy) { Text(stringResource(R.string.wifi_cancel)) }
        }
    )
}
