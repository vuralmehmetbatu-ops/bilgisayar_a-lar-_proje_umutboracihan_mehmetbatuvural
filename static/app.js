// Dosya islemleri (liste / yukle / indir / sil) ve URL sabitleri: include/transfer_protocol.hpp
// Sunucu: tum arabirimlerde dinleme, varsayilan port / veri dizini -> ayni baslik dosyasindaki server::

let token = "";
let me = "";
let role = "";

const authView = document.getElementById("authView");
const appView = document.getElementById("appView");
const loginForm = document.getElementById("loginForm");
const registerForm = document.getElementById("registerForm");
const authMsg = document.getElementById("authMsg");
const filesEl = document.getElementById("files");
const fileInput = document.getElementById("fileInput");
const selectedFile = document.getElementById("selectedFile");
const uploadBtn = document.getElementById("uploadBtn");

async function apiFetchJson(url, options = {}) {
  const res = await fetch(url, options);
  return res.json();
}

function setAuthMessage(msg, ok = false) {
  authMsg.textContent = msg;
  authMsg.classList.remove("ok", "err");
  if (msg) authMsg.classList.add(ok ? "ok" : "err");
}

function authHeaders() {
  return token ? { Authorization: "Bearer " + token } : {};
}

function showAuth(registerMode) {
  registerForm.classList.toggle("hidden", !registerMode);
  loginForm.classList.toggle("hidden", registerMode);
  setAuthMessage("");
}

function scrollToUpload() {
  document.getElementById("uploadSection").scrollIntoView({ behavior: "smooth", block: "start" });
}

function scrollToFiles() {
  document.getElementById("filesSection").scrollIntoView({ behavior: "smooth", block: "start" });
}

function openDashboard() {
  authView.classList.add("hidden");
  appView.classList.remove("hidden");
  document.getElementById("who").textContent = `Giris: ${me} (${role})`;
  selectedFile.textContent = "Henuz dosya secilmedi";
  uploadBtn.disabled = true;
}

async function deleteByName(name) {
  await apiFetchJson("/api/files?name=" + encodeURIComponent(name), {
    method: "DELETE",
    headers: { ...authHeaders() },
  });
  await listFiles();
}

function openAuth() {
  appView.classList.add("hidden");
  authView.classList.remove("hidden");
  showAuth(false);
}

async function registerUser() {
  const username = document.getElementById("regUser").value.trim();
  const password = document.getElementById("regPass").value;
  const roleVal = document.getElementById("regRole").value;

  const data = await apiFetchJson("/api/register", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ username, password, role: roleVal }),
  });

  if (data.ok) {
    setAuthMessage("Kayit basarili. Simdi giris yapabilirsin.", true);
    showAuth(false);
    document.getElementById("loginUser").value = username;
    document.getElementById("loginPass").focus();
  } else {
    setAuthMessage(data.message || "Kayit basarisiz");
  }
}

async function login() {
  const username = document.getElementById("loginUser").value.trim();
  const password = document.getElementById("loginPass").value;

  const data = await apiFetchJson("/api/login", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ username, password }),
  });

  if (!data.ok) {
    setAuthMessage(data.message || "Giris basarisiz");
    return;
  }

  token = data.token;
  me = data.username;
  role = data.role;
  openDashboard();
  await listFiles();
}

async function logout() {
  if (token) {
    await apiFetchJson("/api/logout", { method: "POST", headers: { ...authHeaders() } });
  }
  token = "";
  me = "";
  role = "";
  openAuth();
}

async function listFiles() {
  const data = await apiFetchJson("/api/files", { headers: { ...authHeaders() } });
  filesEl.innerHTML = "";

  if (!data.ok) {
    filesEl.textContent = data.message || "Liste alinamadi";
    return;
  }
  if (!data.files.length) {
    filesEl.innerHTML = '<div style="padding:10px;color:#6f7c91;">Henuz dosya yok.</div>';
    return;
  }

  for (const f of data.files) {
    const row = document.createElement("div");
    row.className = "file-row";

    const icon = document.createElement("div");
    icon.className = "file-icon";
    icon.textContent = "F";

    const text = document.createElement("div");
    text.className = "file-meta";
    text.innerHTML = `<strong>${f.name}</strong><span>Yukleyen: ${f.owner}<br>${f.size} bytes</span>`;

    const actions = document.createElement("div");
    actions.className = "file-actions";

    const dlBtn = document.createElement("button");
    dlBtn.className = "share-btn";
    dlBtn.textContent = "Indir";
    dlBtn.onclick = () => {
      window.open(`/api/download?name=${encodeURIComponent(f.name)}&token=${encodeURIComponent(token)}`, "_blank");
    };

    const delBtn = document.createElement("button");
    delBtn.className = "inline-delete-btn";
    delBtn.textContent = "Sil";
    delBtn.onclick = async () => {
      await deleteByName(f.name);
    };

    actions.appendChild(dlBtn);
    actions.appendChild(delBtn);
    row.appendChild(icon);
    row.appendChild(text);
    row.appendChild(actions);
    filesEl.appendChild(row);
  }
}

async function uploadFile() {
  if (!token) {
    selectedFile.textContent = "Once giris yapmalisin.";
    return;
  }
  const file = fileInput.files[0];
  if (!file) {
    selectedFile.textContent = "Lutfen once bir dosya sec.";
    return;
  }

  selectedFile.textContent = `Yukleniyor: ${file.name}`;
  const data = await apiFetchJson("/api/upload?name=" + encodeURIComponent(file.name), {
    method: "POST",
    headers: { ...authHeaders() },
    body: file,
  });
  fileInput.value = "";
  uploadBtn.disabled = true;
  selectedFile.textContent = data.ok ? `Yuklendi: ${file.name}` : data.message || "Yukleme basarisiz";
  await listFiles();
}

document.getElementById("showRegister").addEventListener("click", () => showAuth(true));
document.getElementById("showLogin").addEventListener("click", () => showAuth(false));
document.getElementById("logoutBtn").addEventListener("click", logout);
document.getElementById("refreshBtnTop").addEventListener("click", listFiles);
document.getElementById("goFilesBtn").addEventListener("click", scrollToFiles);
document.getElementById("navUpload").addEventListener("click", (e) => { e.preventDefault(); scrollToUpload(); });
document.getElementById("navFiles").addEventListener("click", (e) => { e.preventDefault(); scrollToFiles(); });
uploadBtn.addEventListener("click", uploadFile);

fileInput.addEventListener("change", () => {
  if (fileInput.files.length > 0) {
    selectedFile.textContent = `Secilen dosya: ${fileInput.files[0].name}`;
    uploadBtn.disabled = false;
  } else {
    selectedFile.textContent = "Henuz dosya secilmedi";
    uploadBtn.disabled = true;
  }
});

loginForm.addEventListener("submit", async (e) => {
  e.preventDefault();
  await login();
});

registerForm.addEventListener("submit", async (e) => {
  e.preventDefault();
  await registerUser();
});

openAuth();
