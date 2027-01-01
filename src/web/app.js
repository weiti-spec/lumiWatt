(() => {
  'use strict';

  const LANG = window.__LW_LANG__ || 'en';
  const I18N = window.__LW_I18N__ || {};
  const nf0 = new Intl.NumberFormat(LANG, { maximumFractionDigits: 0 });
  const nf3 = new Intl.NumberFormat(LANG, { minimumFractionDigits: 3, maximumFractionDigits: 3 });
  const dtf = new Intl.DateTimeFormat(LANG, { dateStyle: 'short', timeStyle: 'medium' });
  const tf = new Intl.DateTimeFormat(LANG, { hour: '2-digit', minute: '2-digit' });

  const t = (key, vars = {}) => {
    let s = I18N[key] || key;
    for (const [k, v] of Object.entries(vars)) s = s.replace(`{${k}}`, String(v));
    return s;
  };

  const $ = (id) => document.getElementById(id);

  function applyI18n() {
    document.documentElement.lang = LANG;
    document.querySelectorAll('[data-i18n]').forEach((el) => {
      el.textContent = t(el.getAttribute('data-i18n'));
    });
  }

  function showBanner(msg, isErr = false) {
    const b = $('banner');
    b.textContent = msg;
    b.className = 'banner' + (isErr ? ' err' : '');
    b.hidden = false;
    clearTimeout(showBanner._t);
    showBanner._t = setTimeout(() => { b.hidden = true; }, 5000);
  }

  function fmtUptime(sec) {
    const d = Math.floor(sec / 86400);
    const h = Math.floor((sec % 86400) / 3600);
    const m = Math.floor((sec % 3600) / 60);
    return (d > 0 ? `${d}d ` : '') + `${h}h ${m}m`;
  }

  function fmtTimestamp(iso, uptimeSec) {
    if (!iso) return `up ${fmtUptime(uptimeSec || 0)}`;
    const dt = new Date(iso);
    return Number.isNaN(dt.getTime()) ? iso : dtf.format(dt);
  }

  async function api(path, opts = {}) {
    const res = await fetch(path, opts);
    const data = await res.json().catch(() => ({}));
    if (!res.ok) throw new Error(data.errorKey ? t(data.errorKey) : `HTTP ${res.status}`);
    return data;
  }

  // Tabs
  document.querySelectorAll('.tab').forEach((btn) => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.tab').forEach((b) => b.classList.remove('active'));
      document.querySelectorAll('.view').forEach((v) => v.classList.remove('active'));
      btn.classList.add('active');
      $(`view-${btn.dataset.tab}`).classList.add('active');
      if (btn.dataset.tab === 'logs') loadLogs();
      if (btn.dataset.tab === 'settings') loadConfig();
    });
  });

  // Canvas 24h chart
  function drawBarChart(canvasId, tipId, values, lastBucketIso, colorVar) {
    const canvas = $(canvasId);
    const ctx = canvas.getContext('2d');
    const dpr = window.devicePixelRatio || 1;
    const width = canvas.clientWidth || 320;
    const height = 170;
    canvas.width = Math.round(width * dpr);
    canvas.height = Math.round(height * dpr);
    ctx.scale(dpr, dpr);
    ctx.clearRect(0, 0, width, height);

    const style = getComputedStyle(document.documentElement);
    const barColor = style.getPropertyValue(colorVar).trim() || '#0a7f5a';
    const muted = style.getPropertyValue('--muted').trim() || '#777';
    const border = style.getPropertyValue('--border').trim() || '#ccc';

    const valid = values.filter((v) => v !== null && v >= 0);
    if (!valid.length) {
      ctx.fillStyle = muted;
      ctx.font = '13px system-ui, sans-serif';
      ctx.textAlign = 'center';
      ctx.fillText(t('dashboard.chart_no_data'), width / 2, height / 2);
      return;
    }

    const padL = 42, padB = 22, padT = 10, padR = 8;
    const cw = width - padL - padR;
    const ch = height - padT - padB;
    const maxV = Math.max(10, ...valid);

    ctx.strokeStyle = border;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(padL, padT);
    ctx.lineTo(padL, padT + ch);
    ctx.lineTo(padL + cw, padT + ch);
    ctx.stroke();

    ctx.fillStyle = muted;
    ctx.font = '11px system-ui, sans-serif';
    ctx.textAlign = 'right';
    ctx.fillText(`${nf0.format(maxV)} Wh`, padL - 4, padT + 10);
    ctx.fillText('0', padL - 4, padT + ch);

    const step = cw / values.length;
    ctx.fillStyle = barColor;
    values.forEach((v, i) => {
      if (v === null || v < 0) return;
      const bh = (v / maxV) * ch;
      const x = padL + i * step;
      ctx.fillRect(x, padT + ch - bh, Math.max(1.5, step - 1), bh);
    });

    canvas._data = { values, lastBucketIso, padL, cw, step };
    if (!canvas._bound) {
      canvas._bound = true;
      canvas.addEventListener('pointermove', (e) => {
        const d = canvas._data;
        const tip = $(tipId);
        if (!d) return;
        const r = canvas.getBoundingClientRect();
        const idx = Math.floor((e.clientX - r.left - d.padL) / d.step);
        if (idx < 0 || idx >= d.values.length || d.values[idx] === null) {
          tip.hidden = true;
          return;
        }
        let label = `#${idx + 1}`;
        if (d.lastBucketIso) {
          const endMs = new Date(d.lastBucketIso).getTime();
          if (!Number.isNaN(endMs)) {
            const slotMs = endMs - (d.values.length - 1 - idx) * 900000;
            label = tf.format(new Date(slotMs));
          }
        }
        tip.textContent = `${label}: ${nf0.format(d.values[idx])} Wh`;
        tip.hidden = false;
      });
      canvas.addEventListener('pointerleave', () => { $(tipId).hidden = true; });
    }
  }

  let timeSyncedOnce = false;
  let lastHistory = null;
  let showExport = true;
  let caps = { tls: true, ota: true, maxUploadBytes: 0 };
  let otaBusy = false;

  function applyCapabilities() {
    if (!caps.tls) {
      $('cfg-mqttTlsEnabled').checked = false;
      $('cfg-mqttTlsEnabled').disabled = true;
      $('mqtt-tls-fields').hidden = true;
      $('mqtt-tls-unsupported').hidden = false;
    } else {
      $('cfg-mqttTlsEnabled').disabled = false;
      $('mqtt-tls-unsupported').hidden = true;
    }
    if (!caps.ota) {
      ['cfg-otaMode', 'cfg-otaTargetLang', 'btn-ota-check', 'btn-ota-install', 'ota-file', 'btn-ota-upload'].forEach((id) => {
        const el = $(id);
        if (el) el.disabled = true;
      });
      $('ota-unsupported').hidden = false;
      $('ota-manual-card').hidden = true;
    } else {
      ['cfg-otaMode', 'cfg-otaTargetLang', 'btn-ota-check', 'btn-ota-install', 'ota-file', 'btn-ota-upload'].forEach((id) => {
        const el = $(id);
        if (el) el.disabled = false;
      });
      $('ota-unsupported').hidden = true;
      $('ota-manual-card').hidden = false;
    }
  }

  async function loadStatus() {
    if (otaBusy) return;
    try {
      const s = await api('/api/status');
      $('device-title').textContent = s.deviceName || t('app.title');
      document.title = s.deviceName || t('app.title');
      if (s.capabilities) {
        caps = {
          tls: s.capabilities.tls !== false,
          ota: s.capabilities.ota !== false,
          maxUploadBytes: Number(s.capabilities.maxUploadBytes || 0)
        };
        applyCapabilities();
      }

      // Offline NTP fallback: sync browser UTC epoch once if device has no clock yet
      if (!s.timestamp && !timeSyncedOnce) {
        timeSyncedOnce = true;
        api('/api/system/time', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ epoch: Math.floor(Date.now() / 1000) })
        }).catch(() => {});
      }

      const m = s.meter || {};
      $('st-meter').className = 'status-card ' + (m.validFrames > 0 ? (m.pinOrInfLikelyInactive ? 'warn' : 'ok') : 'warn');
      $('st-meter-val').textContent = m.protocol ? m.protocol.toUpperCase() : '—';
      $('st-meter-sub').textContent = m.ageSec >= 0 ? t('status.last_frame', { sec: nf0.format(m.ageSec) }) : t('status.no_frame');
      $('pin-warning').hidden = !m.pinOrInfLikelyInactive;

      const w = s.wifi || {};
      $('st-wifi').className = 'status-card ' + (w.connected ? 'ok' : (w.apActive ? 'warn' : 'err'));
      $('st-wifi-val').textContent = w.connected ? (w.ssid || t('common.connected')) : (w.apActive ? t('status.ap_active') : t('common.disconnected'));
      $('st-wifi-sub').textContent = w.connected ? `${w.ip || ''} · ${t('status.rssi', { dbm: w.rssi })}` : (w.apIp || '');

      const mq = s.mqtt || {};
      $('st-mqtt').className = 'status-card ' + (!mq.enabled ? '' : (mq.connected ? 'ok' : 'err'));
      $('st-mqtt-val').textContent = !mq.enabled ? t('common.disabled') : (mq.connected ? t('common.connected') : t('common.disconnected'));
      $('st-mqtt-sub').textContent = mq.enabled ? (mq.tls ? t('status.tls_on') : t('status.tls_off')) : '';

      $('st-sys').className = 'status-card ok';
      $('st-sys-val').textContent = `v${s.version || '?'}`;
      $('st-sys-sub').textContent = `${s.hardware ? s.hardware + ' · ' : ''}${fmtUptime(s.uptimeSec || 0)} · ${nf0.format(Math.round((s.freeHeap || 0) / 1024))} KB`;

      if (m.hasPower) {
        $('live-power').textContent = nf0.format(m.powerW);
        const dir = $('live-power-dir');
        dir.textContent = m.powerW < 0 ? t('dashboard.power_export') : t('dashboard.power_import');
        dir.className = 'badge ' + (m.powerW < 0 ? 'export' : 'import');
      } else {
        $('live-power').textContent = '—';
        $('live-power-dir').textContent = '—';
        $('live-power-dir').className = 'badge';
      }

      $('total-import').textContent = m.hasImport ? nf3.format(m.importKwh) : '—';
      $('total-export').textContent = m.hasExport ? nf3.format(m.exportKwh) : '—';
      $('export-card').hidden = !!s.hideExportInUi;

      const pinInfo = s.pin || {};
      const pinStatus = $('pin-status');
      const pinBtn = document.querySelector('#pin-form button[type="submit"]');
      if (pinInfo.state === 'sending') {
        pinStatus.textContent = t('settings.pin.status_sending');
        pinStatus.hidden = false;
        if (pinBtn) pinBtn.disabled = true;
      } else if (pinInfo.state === 'verifying') {
        pinStatus.textContent = t('settings.pin.status_verifying');
        pinStatus.hidden = false;
        if (pinBtn) pinBtn.disabled = true;
      } else {
        if (pinBtn) pinBtn.disabled = false;
        if (pinInfo.result === 'ok') {
          pinStatus.textContent = t('settings.pin.status_ok');
          pinStatus.hidden = false;
        } else if (pinInfo.result === 'failed') {
          pinStatus.textContent = t('settings.pin.status_failed');
          pinStatus.hidden = false;
        } else {
          pinStatus.hidden = true;
        }
      }
    } catch (err) {
      showBanner(err.message, true);
    }
  }

  async function loadHistory() {
    try {
      const h = await api('/api/history');
      lastHistory = h;
      drawBarChart('chart-import', 'tip-import', h.importWh || [], h.lastBucketEpoch, '--accent');
      if (showExport) {
        drawBarChart('chart-export', 'tip-export', h.exportWh || [], h.lastBucketEpoch, '--export');
      }
    } catch (_) {}
  }

  $('toggle-export').addEventListener('click', () => {
    showExport = !showExport;
    $('export-chart-body').hidden = !showExport;
    if (showExport && lastHistory) {
      drawBarChart('chart-export', 'tip-export', lastHistory.exportWh || [], lastHistory.lastBucketEpoch, '--export');
    }
  });

  // Logs & IR Raw Capture
  let lastLogsText = '';
  async function loadLogs() {
    try {
      const data = await api('/api/logs');
      $('reset-reason').textContent = data.resetReason || '—';
      const maxLvl = Number($('log-filter').value);
      const lines = (data.entries || [])
        .filter((e) => e.levelNum <= maxLvl)
        .map((e) => `[${fmtTimestamp(e.timestamp, e.uptimeSec)}] [${e.level}] [${e.module}] ${e.msg}`);
      lastLogsText = lines.join('\n');
      $('log-output').textContent = lastLogsText || t('logs.empty');
    } catch (err) {
      showBanner(err.message, true);
    }
  }
  $('log-filter').addEventListener('change', loadLogs);
  $('btn-refresh-logs').addEventListener('click', loadLogs);
  $('btn-export-logs').addEventListener('click', () => {
    const content = `LumiWatt Diagnostic Log\nLang: ${LANG}\nReset: ${$('reset-reason').textContent}\nExported (UTC): ${new Date().toISOString()}\n\n${lastLogsText}\n`;
    const blob = new Blob([content], { type: 'text/plain;charset=utf-8' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = `lumiwatt-log-${new Date().toISOString().slice(0, 10)}.txt`;
    a.click();
    URL.revokeObjectURL(a.href);
  });

  $('btn-ir-capture').addEventListener('click', async () => {
    $('ir-raw-output').textContent = t('logs.ir_capture_running');
    try {
      const res = await api('/api/debug/ir-raw?start=1');
      if (res.capturing) {
        setTimeout(async () => {
          const done = await api('/api/debug/ir-raw');
          $('ir-raw-output').textContent = done.bytes > 0 ? `HEX:\n${done.hex}\n\nASCII:\n${done.ascii}` : t('logs.ir_capture_empty');
        }, 5400);
      } else {
        $('ir-raw-output').textContent = res.bytes > 0 ? `HEX:\n${res.hex}\n\nASCII:\n${res.ascii}` : t('logs.ir_capture_empty');
      }
    } catch (err) {
      showBanner(err.message, true);
    }
  });
  $('btn-ir-copy').addEventListener('click', async () => {
    await navigator.clipboard.writeText($('ir-raw-output').textContent).catch(() => {});
    showBanner(t('common.copied'));
  });

  // Settings
  function updatePinHint() {
    const id = $('cfg-meterProfileId').value;
    $('pin-hint').textContent = id === 'iskra_mt631' ? t('pin.hint.iskra_mt631') : t('pin.hint.generic');
  }
  $('cfg-meterProfileId').addEventListener('change', updatePinHint);
  $('cfg-wifiStaticIp').addEventListener('change', () => { $('static-ip-fields').hidden = !$('cfg-wifiStaticIp').checked; });
  $('cfg-mqttTlsEnabled').addEventListener('change', () => { $('mqtt-tls-fields').hidden = !$('cfg-mqttTlsEnabled').checked; });

  async function loadConfig() {
    try {
      const c = await api('/api/config');
      const setVal = (id, v) => { const el = $(id); if (el) el.value = v ?? ''; };
      const setChk = (id, v) => { const el = $(id); if (el) el.checked = !!v; };
      setVal('cfg-deviceName', c.deviceName);
      setVal('cfg-wifiSsid', c.wifiSsid);
      setVal('cfg-wifiPass', '');
      setChk('cfg-wifiStaticIp', c.wifiStaticIp);
      $('static-ip-fields').hidden = !c.wifiStaticIp;
      setVal('cfg-ip', c.ip);
      setVal('cfg-gateway', c.gateway);
      setVal('cfg-subnet', c.subnet);
      setVal('cfg-dns', c.dns);
      setVal('cfg-apSsid', c.apSsid);
      setVal('cfg-apPass', '');
      setVal('cfg-meterProfileId', c.meterProfileId);
      setChk('cfg-hideExportInUi', c.hideExportInUi);
      setVal('cfg-customProtocol', String(c.customProtocol ?? 0));
      setVal('cfg-customBaud', c.customBaud);
      setVal('cfg-obisImport', c.obisImport);
      setVal('cfg-obisExport', c.obisExport);
      setVal('cfg-obisPower', c.obisPower);
      setChk('cfg-irTxInvert', c.irTxInvert);
      setChk('cfg-mqttEnabled', c.mqttEnabled);
      setVal('cfg-mqttHost', c.mqttHost);
      setVal('cfg-mqttPort', c.mqttPort);
      setVal('cfg-mqttUser', c.mqttUser);
      setVal('cfg-mqttPass', '');
      setVal('cfg-mqttBaseTopic', c.mqttBaseTopic);
      setVal('cfg-mqttIntervalSec', c.mqttIntervalSec);
      setChk('cfg-mqttRetain', c.mqttRetain);
      setChk('cfg-haDiscoveryEnabled', c.haDiscoveryEnabled);
      setVal('cfg-haDiscoveryPrefix', c.haDiscoveryPrefix);
      setChk('cfg-mqttTlsEnabled', c.mqttTlsEnabled);
      $('mqtt-tls-fields').hidden = !c.mqttTlsEnabled;
      setChk('cfg-mqttTlsInsecure', c.mqttTlsInsecure);
      setVal('cfg-mqttTlsFingerprint', c.mqttTlsFingerprint);
      setVal('cfg-mqttCaCert', c.mqttCaCert);
      setVal('cfg-logLevel', String(c.logLevel ?? 2));
      setChk('cfg-syslogEnabled', c.syslogEnabled);
      setVal('cfg-syslogHost', c.syslogHost);
      setVal('cfg-syslogPort', c.syslogPort);
      setVal('cfg-otaMode', String(c.otaMode ?? 1));
      setVal('cfg-otaTargetLang', c.otaTargetLang || LANG);
      applyCapabilities();
      updatePinHint();
    } catch (err) {
      showBanner(err.message, true);
    }
  }

  $('btn-wifi-scan').addEventListener('click', async () => {
    const list = $('wifi-scan-list');
    list.hidden = false;
    list.textContent = t('common.loading');
    try {
      const data = await api('/api/wifi/scan');
      list.innerHTML = '';
      (data.networks || []).forEach((n) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'btn small';
        b.textContent = `${n.ssid} (${n.rssi} dBm)`;
        b.addEventListener('click', () => { $('cfg-wifiSsid').value = n.ssid; });
        list.appendChild(b);
      });
    } catch (err) {
      list.textContent = err.message;
    }
  });

  $('settings-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!e.target.checkValidity()) {
      const first = e.target.querySelector(':invalid');
      if (first) first.focus();
      return;
    }
    const payload = {
      deviceName: $('cfg-deviceName').value.trim(),
      wifiSsid: $('cfg-wifiSsid').value,
      wifiPass: $('cfg-wifiPass').value,
      wifiStaticIp: $('cfg-wifiStaticIp').checked,
      ip: $('cfg-ip').value.trim(),
      gateway: $('cfg-gateway').value.trim(),
      subnet: $('cfg-subnet').value.trim(),
      dns: $('cfg-dns').value.trim(),
      apSsid: $('cfg-apSsid').value.trim(),
      apPass: $('cfg-apPass').value,
      meterProfileId: $('cfg-meterProfileId').value,
      hideExportInUi: $('cfg-hideExportInUi').checked,
      customProtocol: Number($('cfg-customProtocol').value),
      customBaud: Number($('cfg-customBaud').value),
      obisImport: $('cfg-obisImport').value.trim(),
      obisExport: $('cfg-obisExport').value.trim(),
      obisPower: $('cfg-obisPower').value.trim(),
      irTxInvert: $('cfg-irTxInvert').checked,
      mqttEnabled: $('cfg-mqttEnabled').checked,
      mqttHost: $('cfg-mqttHost').value.trim(),
      mqttPort: Number($('cfg-mqttPort').value),
      mqttUser: $('cfg-mqttUser').value,
      mqttPass: $('cfg-mqttPass').value,
      mqttBaseTopic: $('cfg-mqttBaseTopic').value.trim(),
      mqttIntervalSec: Number($('cfg-mqttIntervalSec').value),
      mqttRetain: $('cfg-mqttRetain').checked,
      haDiscoveryEnabled: $('cfg-haDiscoveryEnabled').checked,
      haDiscoveryPrefix: $('cfg-haDiscoveryPrefix').value.trim(),
      mqttTlsEnabled: caps.tls ? $('cfg-mqttTlsEnabled').checked : false,
      mqttTlsInsecure: $('cfg-mqttTlsInsecure').checked,
      mqttTlsFingerprint: $('cfg-mqttTlsFingerprint').value.trim(),
      mqttCaCert: $('cfg-mqttCaCert').value.trim(),
      logLevel: Number($('cfg-logLevel').value),
      syslogEnabled: $('cfg-syslogEnabled').checked,
      syslogHost: $('cfg-syslogHost').value.trim(),
      syslogPort: Number($('cfg-syslogPort').value),
      otaMode: Number($('cfg-otaMode').value),
      otaTargetLang: $('cfg-otaTargetLang').value
    };
    try {
      await api('/api/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });
      showBanner(t('common.saved'));
      $('cfg-wifiPass').value = '';
      $('cfg-mqttPass').value = '';
      $('cfg-apPass').value = '';
    } catch (err) {
      showBanner(err.message, true);
    }
  });

  // PIN Assistant
  $('pin-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!e.target.checkValidity()) {
      const first = e.target.querySelector(':invalid');
      if (first) first.focus();
      return;
    }
    const pin = $('pin-input').value;
    try {
      await api('/api/pin/send', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          pin,
          enableInf: $('pin-inf').checked,
          disablePin: $('pin-disable').checked,
          infSteps: Number($('pin-steps').value) || 0
        })
      });
      $('pin-input').value = '';
      showBanner(t('settings.pin.sent'));
    } catch (err) {
      showBanner(err.message, true);
    }
  });

  // OTA check/install/manual upload
  $('btn-ota-check').addEventListener('click', async () => {
    $('ota-status').textContent = t('common.loading');
    otaBusy = true;
    try {
      const res = await api('/api/system/ota', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'check', targetLang: $('cfg-otaTargetLang').value })
      });
      if (res.updateAvailable) {
        $('ota-status').textContent = t('settings.ota.update_available', { version: res.latestVersion });
        $('btn-ota-install').hidden = false;
      } else {
        $('ota-status').textContent = t('settings.ota.up_to_date');
        $('btn-ota-install').hidden = true;
      }
    } catch (err) {
      $('ota-status').textContent = err.message;
    } finally {
      otaBusy = false;
    }
  });

  $('btn-ota-install').addEventListener('click', async () => {
    otaBusy = true;
    try {
      await api('/api/system/ota', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'install', targetLang: $('cfg-otaTargetLang').value })
      });
      showBanner(t('settings.ota.installing'));
    } catch (err) {
      showBanner(err.message, true);
    } finally {
      otaBusy = false;
    }
  });

  $('ota-upload-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const file = $('ota-file').files[0];
    if (!file) return;
    if (caps.maxUploadBytes > 0 && file.size > caps.maxUploadBytes) {
      showBanner(t('ota.error.too_large_use_updater', {
        size: nf0.format(Math.ceil(file.size / 1024)),
        max: nf0.format(Math.floor(caps.maxUploadBytes / 1024))
      }), true);
      return;
    }
    const fd = new FormData();
    fd.append('firmware', file);
    const btn = $('btn-ota-upload');
    btn.disabled = true;
    otaBusy = true;
    try {
      await api('/api/system/ota', { method: 'POST', body: fd });
      showBanner(t('settings.ota.installing'));
    } catch (err) {
      showBanner(err.message, true);
    } finally {
      otaBusy = false;
      btn.disabled = false;
    }
  });

  // Reboot & 2-step Factory Reset via native <dialog>
  $('btn-reboot').addEventListener('click', async () => {
    await api('/api/system/reset', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'reboot' })
    }).catch(() => {});
    showBanner(t('common.ok'));
  });

  const dlg = $('factory-dialog');
  $('btn-factory-open').addEventListener('click', () => dlg.showModal());
  dlg.addEventListener('close', async () => {
    const val = dlg.returnValue;
    dlg.returnValue = '';
    if (val === 'confirm') {
      try {
        await api('/api/system/reset', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ action: 'factory_reset', confirm: true })
        });
        showBanner(t('common.ok'));
      } catch (err) {
        showBanner(err.message, true);
      }
    }
  });

  // Accessible :user-invalid ARIA sync
  const flagged = new WeakSet();
  const linkError = (el, shown) => {
    const eid = el.dataset.error;
    if (!eid) return;
    const ids = (el.getAttribute('aria-describedby') || '').split(/\s+/).filter((x) => x && x !== eid);
    if (shown) ids.push(eid);
    if (ids.length) el.setAttribute('aria-describedby', ids.join(' '));
    else el.removeAttribute('aria-describedby');
  };
  const syncAria = (el, announce = false) => {
    if (!el.matches?.('input, select, textarea')) return;
    const invalid = el.matches(':user-invalid');
    if (invalid) {
      el.setAttribute('aria-invalid', 'true');
      linkError(el, true);
      flagged.add(el);
      if (announce && el.dataset.error) {
        const msg = $(el.dataset.error);
        if (msg) $('sr-announcer').textContent = msg.textContent;
      }
    } else if (flagged.has(el) || el.getAttribute('aria-invalid') !== 'true') {
      el.setAttribute('aria-invalid', 'false');
      linkError(el, false);
      flagged.delete(el);
    }
  };
  document.querySelectorAll('input, select, textarea').forEach((el) => syncAria(el));
  document.addEventListener('blur', (e) => syncAria(e.target, true), true);
  document.addEventListener('input', (e) => { if (e.target.hasAttribute('aria-invalid')) syncAria(e.target); });
  document.addEventListener('invalid', (e) => syncAria(e.target), true);

  applyI18n();
  loadStatus();
  loadHistory();
  setInterval(loadStatus, 2000);
  setInterval(loadHistory, 60000);
  window.addEventListener('resize', () => {
    if (lastHistory) {
      drawBarChart('chart-import', 'tip-import', lastHistory.importWh || [], lastHistory.lastBucketEpoch, '--accent');
      if (showExport) drawBarChart('chart-export', 'tip-export', lastHistory.exportWh || [], lastHistory.lastBucketEpoch, '--export');
    }
  });
})();
