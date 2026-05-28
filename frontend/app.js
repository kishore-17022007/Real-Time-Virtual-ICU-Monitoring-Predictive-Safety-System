const state = {
  running: false,
  timerId: null,
  loopTimeoutId: null,
  syncTimerId: null,
  backendConnected: false,
  patients: [],
  focusedPatientId: 1,
  alerts: [],
  logs: [],
  simulationConfig: {
    tickMs: 1000,
    perPatientDelayMs: 300
  },
  thresholds: {
    oxygenLow: 90,
    heartRateHigh: 120,
    rrLow: 10,
    rrHigh: 24,
    tempLow: 35,
    tempHigh: 38,
    shockIndexHigh: 0.9
  }
};

const API_STATE = "/api/state";
const API_DOCTOR_ALERT = "/api/doctor-alert";
const ALARM_AUDIO_CANDIDATES = (() => {
  const candidates = [];

  try {
    candidates.push(new URL("beep-06.mp3", window.location.href).href);
  } catch (error) {
    // Ignore URL parsing failures and continue with fallback candidates.
  }

  if (window.location.protocol !== "file:") {
    candidates.push(`${window.location.origin}/frontend/beep-06.mp3`);
  }

  return [...new Set(candidates)];
})();

let audioContext = null;
let audioUnlocked = false;
const seenBackendAlerts = new Set();
const lastBeepAtByPatient = new Map();
const BEEP_COOLDOWN_MS = 5000;
let alarmAudio = null;
let resolvedAlarmSrc = null;

const dom = {
  testSoundBtn: document.getElementById("testSoundBtn"),
  startBtn: document.getElementById("startBtn"),
  stopBtn: document.getElementById("stopBtn"),
  syncStatus: document.getElementById("syncStatus"),
  doctorName: document.getElementById("doctorName"),
  doctorNote: document.getElementById("doctorNote"),
  doctorAlertBtn: document.getElementById("doctorAlertBtn"),
  focusPatient: document.getElementById("focusPatient"),
  heartRateValue: document.getElementById("heartRateValue"),
  oxygenValue: document.getElementById("oxygenValue"),
  bpValue: document.getElementById("bpValue"),
  rrValue: document.getElementById("rrValue"),
  tempValue: document.getElementById("tempValue"),
  heartRateBar: document.getElementById("heartRateBar"),
  oxygenBar: document.getElementById("oxygenBar"),
  bpBar: document.getElementById("bpBar"),
  rrBar: document.getElementById("rrBar"),
  tempBar: document.getElementById("tempBar"),
  riskScoreValue: document.getElementById("riskScoreValue"),
  riskScoreBar: document.getElementById("riskScoreBar"),
  mapValue: document.getElementById("mapValue"),
  shockIndexValue: document.getElementById("shockIndexValue"),
  statusValue: document.getElementById("statusValue"),
  validationChecks: document.getElementById("validationChecks"),
  bedGrid: document.getElementById("bedGrid"),
  alertList: document.getElementById("alertList"),
  logStream: document.getElementById("logStream"),
  toast: document.getElementById("toast"),
  chart: document.getElementById("trendChart")
};

function createPatients() {
  const names = ["Aarav", "Meera", "Ishaan", "Nila", "Rudra", "Siya"];
  return names.map((name, index) => ({
    id: index + 1,
    name,
    heartRate: 72 + Math.floor(Math.random() * 20),
    oxygen: 95 + Math.floor(Math.random() * 4),
    bp: 110 + Math.floor(Math.random() * 18),
    rr: 14 + Math.floor(Math.random() * 4),
    temp: 36 + Math.floor(Math.random() * 2),
    o2Direction: Math.random() > 0.5 ? 1 : -1,
    severity: 0,
    criticalStreak: 0,
    riskScore: 0,
    validation: null,
    history: []
  }));
}

function clamp(value, min, max) {
  return Math.max(min, Math.min(max, value));
}

function randomInt(min, max) {
  return Math.floor(Math.random() * (max - min + 1)) + min;
}

function delay(ms) {
  return new Promise((resolve) => {
    setTimeout(resolve, ms);
  });
}

function ensureAudioContext() {
  if (audioContext) {
    return audioContext;
  }

  const AudioContextCtor = window.AudioContext || window.webkitAudioContext;
  if (!AudioContextCtor) {
    return null;
  }

  audioContext = new AudioContextCtor();
  return audioContext;
}

function ensureAlarmAudio() {
  if (alarmAudio && resolvedAlarmSrc) {
    return alarmAudio;
  }

  const nextSrc = resolvedAlarmSrc || ALARM_AUDIO_CANDIDATES[0];
  alarmAudio = new Audio(nextSrc);
  alarmAudio.preload = "auto";
  alarmAudio.volume = 1;
  return alarmAudio;
}

async function playWithAudioCandidates() {
  for (const src of ALARM_AUDIO_CANDIDATES) {
    try {
      const clip = new Audio(src);
      clip.preload = "auto";
      clip.volume = 1;
      clip.currentTime = 0;
      await clip.play();
      resolvedAlarmSrc = src;
      return true;
    } catch (error) {
      // Try next source candidate.
    }
  }

  return false;
}

function unlockAudio() {
  const context = ensureAudioContext();
  const clip = ensureAlarmAudio();
  if (!context) {
    clip.play().then(() => {
      clip.pause();
      clip.currentTime = 0;
      audioUnlocked = true;
    }).catch(() => {});
    return;
  }

  if (context.state === "suspended") {
    context.resume().then(() => {
      audioUnlocked = true;

      // Prime the audio pipeline on first user gesture (helps on Safari/iOS).
      const primeOsc = context.createOscillator();
      const primeGain = context.createGain();
      primeGain.gain.value = 0.00001;
      primeOsc.frequency.value = 440;
      primeOsc.connect(primeGain);
      primeGain.connect(context.destination);
      const t = context.currentTime;
      primeOsc.start(t);
      primeOsc.stop(t + 0.01);

      clip.play().then(() => {
        clip.pause();
        clip.currentTime = 0;
      }).catch(() => {});
    }).catch(() => {});
  } else {
    audioUnlocked = true;

    clip.play().then(() => {
      clip.pause();
      clip.currentTime = 0;
    }).catch(() => {});
  }
}

function speakCriticalPatient(patientId) {
  if (!("speechSynthesis" in window)) {
    return;
  }

  window.speechSynthesis.cancel();
  const utterance = new SpeechSynthesisUtterance(String(patientId));
  utterance.rate = 1;
  utterance.pitch = 1;
  utterance.volume = 1;
  window.speechSynthesis.speak(utterance);
}

function playCriticalBeep(patientId) {
  const playClipBurst = () => playWithAudioCandidates();

  // Always run synthetic siren as backup so an audible alarm still happens
  // if media playback is blocked or delayed.
  playGeneratedSiren(patientId);

  playClipBurst().then((played) => {
    if (!played) {
      return;
    }

    // Repeat once shortly after for better audibility.
    setTimeout(() => {
      playClipBurst().catch(() => {});
    }, 450);
  });

  speakCriticalPatient(patientId);
}

function playGeneratedSiren(patientId) {
  const context = ensureAudioContext();
  if (!context) {
    speakCriticalPatient(patientId);
    return;
  }

  if (context.state === "suspended") {
    context.resume().then(() => {
      audioUnlocked = true;
      playCriticalBeep(patientId);
    }).catch(() => {});
    return;
  }

  const now = context.currentTime;

  // Multi-pulse two-tone siren that is more audible on laptop speakers.
  [0, 0.22, 0.44, 0.66].forEach((offset, i) => {
    const oscillator = context.createOscillator();
    const gain = context.createGain();
    oscillator.type = "sawtooth";
    oscillator.frequency.value = i % 2 === 0 ? 560 : 760;
    gain.gain.value = 0.0001;

    oscillator.connect(gain);
    gain.connect(context.destination);

    gain.gain.setValueAtTime(0.0001, now + offset);
    gain.gain.exponentialRampToValueAtTime(0.7, now + offset + 0.03);
    gain.gain.exponentialRampToValueAtTime(0.0001, now + offset + 0.19);

    oscillator.start(now + offset);
    oscillator.stop(now + offset + 0.2);
  });

  speakCriticalPatient(patientId);
}

function testAlarmSound() {
  unlockAudio();
  const patientId = state.focusedPatientId || 1;
  setTimeout(() => playCriticalBeep(patientId), 120);
  showToast(`Alarm test for P${patientId}`);
}

function isMostSevereCriticalCase(patient) {
  const criticalStatus = patient.validation?.status === "Critical";
  if (!criticalStatus) {
    return false;
  }

  const now = Date.now();
  const lastBeepAt = lastBeepAtByPatient.get(patient.id) || 0;
  if (now - lastBeepAt < BEEP_COOLDOWN_MS) {
    return false;
  }

  lastBeepAtByPatient.set(patient.id, now);
  return true;
}

function isMostSevereBackendAlert(alert) {
  const patient = state.patients.find((p) => p.id === alert.patientId);
  const criticalStatus = patient?.validation?.status === "Critical";
  if (!criticalStatus) {
    return false;
  }

  const patientId = alert.patientId;
  const now = Date.now();
  const lastBeepAt = lastBeepAtByPatient.get(patientId) || 0;
  if (now - lastBeepAt < BEEP_COOLDOWN_MS) {
    return false;
  }

  lastBeepAtByPatient.set(patientId, now);
  return true;
}

function nextVitals(patient) {
  patient.heartRate = clamp(patient.heartRate + randomInt(-7, 7), 60, 140);

  if (Math.random() < 0.22) {
    patient.o2Direction *= -1;
  }
  patient.oxygen = clamp(patient.oxygen + patient.o2Direction * randomInt(0, 2), 85, 100);

  patient.bp = clamp(patient.bp + randomInt(-6, 6), 90, 160);
  patient.rr = clamp(patient.rr + randomInt(-2, 2), 8, 32);
  patient.temp = clamp(patient.temp + randomInt(-1, 1), 34, 41);
}

function buildValidation(patient) {
  const estimatedMap = Math.round(patient.bp * 0.67 + 20);
  const shockIndex = patient.heartRate / Math.max(1, patient.bp);

  const checks = [
    { label: "Oxygen >= 90", pass: patient.oxygen >= state.thresholds.oxygenLow, points: 3 },
    { label: "Heart rate <= 120", pass: patient.heartRate <= state.thresholds.heartRateHigh, points: 2 },
    { label: "Respiration 10-24", pass: patient.rr >= state.thresholds.rrLow && patient.rr <= state.thresholds.rrHigh, points: 2 },
    { label: "Temperature 35-38", pass: patient.temp >= state.thresholds.tempLow && patient.temp <= state.thresholds.tempHigh, points: 2 },
    { label: "Shock index <= 0.9", pass: shockIndex <= state.thresholds.shockIndexHigh, points: 2 },
    { label: "Estimated MAP >= 65", pass: estimatedMap >= 65, points: 1 }
  ];

  const failedPoints = checks.filter((c) => !c.pass).reduce((sum, c) => sum + c.points, 0);
  const riskScore = Math.min(100, failedPoints * 10);

  let status = "Stable";
  if (riskScore >= 60) {
    status = "Critical";
  } else if (riskScore >= 30) {
    status = "Watch";
  }

  return { checks, riskScore, status, estimatedMap, shockIndex };
}

function evaluateSeverity(patient) {
  const validation = buildValidation(patient);
  patient.validation = validation;
  patient.riskScore = validation.riskScore;

  const concerning = validation.riskScore >= 30;
  if (concerning) {
    patient.criticalStreak += 1;
  } else {
    patient.criticalStreak = 0;
    patient.severity = Math.max(0, patient.severity - 1);
    return;
  }

  patient.severity = Math.min(5, 1 + Math.floor(patient.criticalStreak / 2) + Math.floor(validation.riskScore / 30));
}

function pushReading(patient) {
  patient.history.push({
    t: new Date().toLocaleTimeString(),
    heartRate: patient.heartRate,
    oxygen: patient.oxygen,
    bp: patient.bp,
    rr: patient.rr,
    temp: patient.temp,
    riskScore: patient.riskScore
  });

  if (patient.history.length > 10) {
    patient.history.shift();
  }
}

function addAlert(patient, type, value, basePriority) {
  const priority = Math.min(100, basePriority + patient.severity * 3);
  const alert = {
    id: `${Date.now()}-${patient.id}-${Math.random()}`,
    patientId: patient.id,
    message: `${type} alert for P${patient.id} (${patient.name}): ${value}`,
    priority,
    escalation: patient.severity,
    ts: new Date().toLocaleTimeString()
  };

  state.alerts.unshift(alert);
  state.alerts.sort((a, b) => b.priority - a.priority);
  state.alerts = state.alerts.slice(0, 16);

  showToast(`CRITICAL: ${alert.message}`);

  if (isMostSevereCriticalCase(patient)) {
    playCriticalBeep(patient.id);
  }
}

function updateAlerts(patient) {
  if (patient.oxygen < state.thresholds.oxygenLow) {
    addAlert(patient, "Oxygen low", `${patient.oxygen}%`, 82);
  }

  if (patient.heartRate > state.thresholds.heartRateHigh) {
    addAlert(patient, "Heart rate high", `${patient.heartRate} bpm`, 78);
  }

  if (patient.rr < state.thresholds.rrLow || patient.rr > state.thresholds.rrHigh) {
    addAlert(patient, "Respiration abnormal", `${patient.rr} bpm`, 79);
  }

  if (patient.temp < state.thresholds.tempLow || patient.temp > state.thresholds.tempHigh) {
    addAlert(patient, "Temperature abnormal", `${patient.temp} C`, 76);
  }

  if (patient.validation && patient.validation.shockIndex > state.thresholds.shockIndexHigh) {
    addAlert(patient, "Shock index high", patient.validation.shockIndex.toFixed(2), 84);
  }

  if (patient.criticalStreak >= 4) {
    addAlert(patient, "Auto-escalation", `streak=${patient.criticalStreak}`, 90);
  }
}

function addLogLine(patient) {
  const line = `[${new Date().toLocaleTimeString()}] P${patient.id} HR:${patient.heartRate} O2:${patient.oxygen} BP:${patient.bp} RR:${patient.rr} T:${patient.temp} score:${patient.riskScore} sev:${patient.severity}`;
  state.logs.unshift(line);
  state.logs = state.logs.slice(0, 60);
}

function severityClass(patient) {
  if (patient.severity >= 3) {
    return "critical";
  }
  if (patient.severity >= 1) {
    return "watch";
  }
  return "stable";
}

function renderGrid() {
  dom.bedGrid.innerHTML = "";

  state.patients.forEach((patient) => {
    const bed = document.createElement("article");
    bed.className = `bed ${severityClass(patient)} ${state.focusedPatientId === patient.id ? "active" : ""}`;
    bed.innerHTML = `
      <span>Bed ${patient.id}</span>
      <strong>P${patient.id} ${patient.name}</strong>
      <span>HR ${patient.heartRate} | O2 ${patient.oxygen}%</span>
      <span>BP ${patient.bp} | RR ${patient.rr}</span>
      <span>T ${patient.temp}C | Score ${patient.riskScore}</span>
    `;
    bed.addEventListener("click", () => {
      state.focusedPatientId = patient.id;
      render();
    });
    dom.bedGrid.appendChild(bed);
  });
}

function renderVitals() {
  const patient = state.patients.find((p) => p.id === state.focusedPatientId);
  if (!patient) {
    dom.focusPatient.textContent = "No patient selected";
    return;
  }

  const status = patient.validation?.status || "Unknown";
  dom.focusPatient.textContent = `P${patient.id} (${patient.name}) - ${status}`;
  dom.heartRateValue.textContent = patient.heartRate;
  dom.oxygenValue.textContent = patient.oxygen;
  dom.bpValue.textContent = patient.bp;
  dom.rrValue.textContent = patient.rr;
  dom.tempValue.textContent = patient.temp;

  dom.heartRateBar.style.width = `${((patient.heartRate - 60) / 80) * 100}%`;
  dom.oxygenBar.style.width = `${((patient.oxygen - 85) / 15) * 100}%`;
  dom.bpBar.style.width = `${((patient.bp - 90) / 70) * 100}%`;
  dom.rrBar.style.width = `${((patient.rr - 8) / 24) * 100}%`;
  dom.tempBar.style.width = `${((patient.temp - 34) / 7) * 100}%`;

  document.getElementById("cardHeartRate").style.borderColor = patient.heartRate > 120 ? "var(--critical)" : "var(--line)";
  document.getElementById("cardOxygen").style.borderColor = patient.oxygen < 90 ? "var(--critical)" : "var(--line)";
  document.getElementById("cardBP").style.borderColor = patient.bp > 145 ? "var(--watch)" : "var(--line)";
  document.getElementById("cardRR").style.borderColor = patient.rr > 24 || patient.rr < 10 ? "var(--critical)" : "var(--line)";
  document.getElementById("cardTemp").style.borderColor = patient.temp > 38 || patient.temp < 35 ? "var(--critical)" : "var(--line)";
}

function renderValidationPanel() {
  const patient = state.patients.find((p) => p.id === state.focusedPatientId);
  if (!patient || !patient.validation) {
    dom.riskScoreValue.textContent = "0";
    dom.riskScoreBar.style.width = "0%";
    dom.mapValue.textContent = "--";
    dom.shockIndexValue.textContent = "--";
    dom.statusValue.textContent = "Waiting";
    dom.validationChecks.innerHTML = "";
    return;
  }

  dom.riskScoreValue.textContent = patient.validation.riskScore;
  dom.riskScoreBar.style.width = `${patient.validation.riskScore}%`;
  dom.mapValue.textContent = patient.validation.estimatedMap;
  dom.shockIndexValue.textContent = patient.validation.shockIndex.toFixed(2);
  dom.statusValue.textContent = patient.validation.status;

  dom.statusValue.style.color = patient.validation.status === "Critical" ? "var(--critical)" :
    patient.validation.status === "Watch" ? "var(--watch)" : "var(--ok)";

  dom.validationChecks.innerHTML = "";
  patient.validation.checks.forEach((check) => {
    const row = document.createElement("li");
    row.className = check.pass ? "pass" : "fail";
    row.textContent = `${check.pass ? "PASS" : "FAIL"} - ${check.label}`;
    dom.validationChecks.appendChild(row);
  });
}

function renderAlerts() {
  dom.alertList.innerHTML = "";

  state.alerts.slice(0, 8).forEach((alert) => {
    const item = document.createElement("li");
    item.textContent = `[${alert.ts}] P${alert.patientId} | ${alert.message} | priority=${alert.priority} | escalation=${alert.escalation}`;
    dom.alertList.appendChild(item);
  });
}

function renderLogs() {
  dom.logStream.innerHTML = "";
  state.logs.forEach((line) => {
    const row = document.createElement("div");
    row.className = "log-line";
    row.textContent = line;
    dom.logStream.appendChild(row);
  });
}

function showToast(message) {
  dom.toast.textContent = message;
  dom.toast.classList.add("show");
  setTimeout(() => dom.toast.classList.remove("show"), 1400);
}

function drawChart() {
  const ctx = dom.chart.getContext("2d");
  const patient = state.patients.find((p) => p.id === state.focusedPatientId);
  if (!ctx) {
    return;
  }

  if (!patient) {
    ctx.clearRect(0, 0, dom.chart.width, dom.chart.height);
    return;
  }

  const data = patient.history.length > 0
    ? patient.history
    : [{
        heartRate: patient.heartRate,
        oxygen: patient.oxygen,
        bp: patient.bp,
        rr: patient.rr,
        temp: patient.temp
      }];
  ctx.clearRect(0, 0, dom.chart.width, dom.chart.height);

  ctx.strokeStyle = "rgba(200, 238, 232, 0.2)";
  ctx.lineWidth = 1;

  for (let i = 0; i < 5; i += 1) {
    const y = 30 + i * 48;
    ctx.beginPath();
    ctx.moveTo(40, y);
    ctx.lineTo(dom.chart.width - 12, y);
    ctx.stroke();
  }

  const lines = [
    { key: "heartRate", color: "#ff8f8f", min: 60, max: 140 },
    { key: "oxygen", color: "#6bf0d2", min: 85, max: 100 },
    { key: "bp", color: "#f4c567", min: 90, max: 160 },
    { key: "rr", color: "#9ea6ff", min: 8, max: 32 },
    { key: "temp", color: "#ffd7a0", min: 34, max: 41 }
  ];

  lines.forEach((line) => {
    if (data.length === 0) {
      return;
    }

    const pointDenominator = Math.max(1, data.length - 1);
    ctx.strokeStyle = line.color;
    ctx.lineWidth = 2;
    ctx.beginPath();

    data.forEach((point, index) => {
      const x = 45 + (index * (dom.chart.width - 70)) / pointDenominator;
      const normalized = (point[line.key] - line.min) / (line.max - line.min);
      const y = dom.chart.height - 24 - normalized * (dom.chart.height - 55);

      if (index === 0) {
        ctx.moveTo(x, y);
      } else {
        ctx.lineTo(x, y);
      }
    });

    if (data.length === 1) {
      // Single-point history still needs a visible marker for focused patient.
      const point = data[0];
      const x = 45;
      const normalized = (point[line.key] - line.min) / (line.max - line.min);
      const y = dom.chart.height - 24 - normalized * (dom.chart.height - 55);
      ctx.arc(x, y, 2.5, 0, Math.PI * 2);
    }

    ctx.stroke();

    data.forEach((point, index) => {
      const x = 45 + (index * (dom.chart.width - 70)) / pointDenominator;
      const normalized = (point[line.key] - line.min) / (line.max - line.min);
      const y = dom.chart.height - 24 - normalized * (dom.chart.height - 55);
      ctx.fillStyle = line.color;
      ctx.beginPath();
      ctx.arc(x, y, 2, 0, Math.PI * 2);
      ctx.fill();
    });
  });

  ctx.fillStyle = "#9ec3be";
  ctx.font = "12px JetBrains Mono";
  ctx.fillText("HR", 8, 18);
  ctx.fillText("O2", 8, 33);
  ctx.fillText("BP", 8, 48);
  ctx.fillText("RR", 8, 63);
  ctx.fillText("Temp", 8, 78);
}

async function simulateTick() {
  for (const patient of state.patients) {
    if (!state.running) {
      return;
    }

    nextVitals(patient);
    evaluateSeverity(patient);
    updateAlerts(patient);
    pushReading(patient);
    addLogLine(patient);

    await delay(state.simulationConfig.perPatientDelayMs);
  }

  const payload = buildSimulatedBackendPayload();
  applyPayload(payload);
  render();
}

async function runSimulationLoop() {
  if (!state.running) {
    return;
  }

  await simulateTick();

  if (!state.running) {
    return;
  }

  state.loopTimeoutId = setTimeout(runSimulationLoop, state.simulationConfig.tickMs);
}

function buildSimulatedBackendPayload() {
  return {
    generatedAt: Date.now(),
    patients: state.patients.map((p) => ({
      id: p.id,
      name: p.name,
      vitals: {
        heartRate: p.heartRate,
        oxygen: p.oxygen,
        bp: p.bp,
        rr: p.rr,
        temp: p.temp
      },
      severity: p.severity,
      riskScore: p.riskScore,
      validation: p.validation,
      criticalStreak: p.criticalStreak,
      history: p.history.slice(-10)
    })),
    alerts: state.alerts.slice(0, 16),
    logs: state.logs.slice(0, 60)
  };
}

function applyPayload(payload) {
  const previous = new Map(state.patients.map((p) => [p.id, p]));
  state.patients = payload.patients.map((p) => ({
    id: p.id,
    name: p.name,
    heartRate: p.vitals.heartRate,
    oxygen: p.vitals.oxygen,
    bp: p.vitals.bp,
    rr: p.vitals.rr,
    temp: p.vitals.temp,
    o2Direction: previous.has(p.id) ? previous.get(p.id).o2Direction : (Math.random() > 0.5 ? 1 : -1),
    severity: p.severity,
    riskScore: p.riskScore,
    validation: p.validation,
    criticalStreak: p.criticalStreak,
    history: p.history
  }));
  state.alerts = payload.alerts;
  state.logs = payload.logs;
}

function mergeBackendPayload(payload) {
  const previous = new Map(state.patients.map((p) => [p.id, p]));

  state.patients = (payload.patients || []).map((p) => {
    const prev = previous.get(p.id);
    const riskScore = clamp(p.riskScore ?? 0, 0, 100);
    const summary = (p.summary || "").toLowerCase();
    const awaitingReview = Boolean(p.awaitingReview);
    const severity = awaitingReview ? 5 : (riskScore >= 60 ? 4 : (riskScore >= 30 ? 2 : 0));
    const history = prev ? [...prev.history] : [];

    history.push({
      t: new Date().toLocaleTimeString(),
      heartRate: p.vitals.heartRate,
      oxygen: p.vitals.oxygen,
      bp: p.vitals.bp,
      rr: p.vitals.rr,
      temp: p.vitals.temp,
      riskScore
    });
    if (history.length > 10) {
      history.shift();
    }

    const validation = buildValidation({
      heartRate: p.vitals.heartRate,
      oxygen: p.vitals.oxygen,
      bp: p.vitals.bp,
      rr: p.vitals.rr,
      temp: p.vitals.temp
    });

    validation.riskScore = riskScore;
    if (awaitingReview) {
      validation.status = "Critical";
    } else if (summary.includes("stable after check")) {
      validation.status = "Stable";
    } else if (riskScore >= 60) {
      validation.status = "Critical";
    } else if (riskScore >= 30) {
      validation.status = "Watch";
    } else {
      validation.status = "Stable";
    }

    validation.checks = [
      { label: "Clinical review complete", pass: !awaitingReview, points: 0 },
      ...validation.checks
    ];

    return {
      id: p.id,
      name: p.name,
      heartRate: p.vitals.heartRate,
      oxygen: p.vitals.oxygen,
      bp: p.vitals.bp,
      rr: p.vitals.rr,
      temp: p.vitals.temp,
      o2Direction: prev ? prev.o2Direction : (Math.random() > 0.5 ? 1 : -1),
      severity,
      criticalStreak: prev ? prev.criticalStreak : 0,
      riskScore,
      validation,
      history
    };
  });

  const mappedAlerts = (payload.alerts || []).map((alert) => ({
    id: `${alert.timestamp}-${alert.patientId}-${Math.random()}`,
    patientId: alert.patientId,
    message: alert.message,
    priority: alert.priority,
    escalation: alert.escalation,
    ts: new Date((alert.timestamp || Date.now() / 1000) * 1000).toLocaleTimeString()
  }));

  mappedAlerts.forEach((alert) => {
    const key = `${alert.patientId}|${alert.ts}|${alert.message}|${alert.priority}|${alert.escalation}`;
    if (!seenBackendAlerts.has(key)) {
      seenBackendAlerts.add(key);
      if (isMostSevereBackendAlert(alert)) {
        playCriticalBeep(alert.patientId);
      }
    }
  });

  state.alerts = mappedAlerts;

  state.logs = (payload.logs || []).slice(0, 60).map((line) => `[${new Date().toLocaleTimeString()}] ${line}`);

  if (!state.patients.find((p) => p.id === state.focusedPatientId) && state.patients.length > 0) {
    state.focusedPatientId = state.patients[0].id;
  }
}

function setSyncStatus(text, connected) {
  dom.syncStatus.textContent = `Backend Sync: ${text}`;
  dom.syncStatus.style.color = connected ? "var(--ok)" : "var(--watch)";
}

async function fetchBackendState() {
  try {
    const response = await fetch(API_STATE, { cache: "no-store" });
    if (!response.ok) {
      throw new Error(`state HTTP ${response.status}`);
    }

    const payload = await response.json();
    mergeBackendPayload(payload);
    render();

    state.backendConnected = true;
    setSyncStatus("Connected", true);
  } catch (error) {
    state.backendConnected = false;
    setSyncStatus("Disconnected", false);
  }
}

async function sendDoctorAlert() {
  if (!state.focusedPatientId) {
    showToast("Select a patient first");
    return;
  }

  const doctor = dom.doctorName.value.trim() || "Doctor";
  const note = dom.doctorNote.value.trim() || "Attend immediately";

  try {
    const response = await fetch(API_DOCTOR_ALERT, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        patientId: state.focusedPatientId,
        doctor,
        note
      })
    });

    if (!response.ok) {
      throw new Error(`alert HTTP ${response.status}`);
    }

    showToast(`Doctor alert sent for P${state.focusedPatientId}`);
    dom.doctorNote.value = "";
  } catch (error) {
    showToast("Failed to send doctor alert");
  }
}

function render() {
  renderGrid();
  renderVitals();
  renderValidationPanel();
  renderAlerts();
  renderLogs();
  drawChart();
}

function startSimulation() {
  if (state.running) {
    return;
  }

  unlockAudio();
  const startupPatientId = state.focusedPatientId || 1;
  setTimeout(() => {
    playCriticalBeep(startupPatientId);
    showToast(`Alarm armed for P${startupPatientId}`);
  }, 120);

  state.running = true;
  dom.startBtn.disabled = true;
  dom.stopBtn.disabled = false;
  state.loopTimeoutId = setTimeout(runSimulationLoop, 0);
  fetchBackendState();
  state.syncTimerId = setInterval(fetchBackendState, 1000);
  setSyncStatus("Starting...", false);
}

function stopSimulation() {
  if (!state.running) {
    return;
  }

  state.running = false;
  dom.startBtn.disabled = false;
  dom.stopBtn.disabled = true;

  if (state.syncTimerId) {
    clearInterval(state.syncTimerId);
    state.syncTimerId = null;
  }

  if (state.loopTimeoutId) {
    clearTimeout(state.loopTimeoutId);
    state.loopTimeoutId = null;
  }

  setSyncStatus("Paused", false);
}

function init() {
  state.patients = createPatients();

  render();

  window.addEventListener("pointerdown", unlockAudio, { once: true });
  window.addEventListener("keydown", unlockAudio, { once: true });

  dom.startBtn.addEventListener("click", startSimulation);
  dom.stopBtn.addEventListener("click", stopSimulation);
  dom.testSoundBtn.addEventListener("click", testAlarmSound);
  dom.doctorAlertBtn.addEventListener("click", sendDoctorAlert);
}

init();
