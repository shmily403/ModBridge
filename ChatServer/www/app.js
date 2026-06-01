const API_BASE_URL = "http://81.68.129.215:8080";
const MAX_MESSAGE_LENGTH = 2000;

const state = {
  sessions: [],
  models: [],
  currentSessionId: "",
  currentModel: "",
  isSending: false,
  toastTimer: null,
};

const els = {
  sessionList: document.getElementById("sessionList"),
  sessionStatus: document.getElementById("sessionStatus"),
  welcomePanel: document.getElementById("welcomePanel"),
  conversationPanel: document.getElementById("conversationPanel"),
  currentModelName: document.getElementById("currentModelName"),
  currentSessionId: document.getElementById("currentSessionId"),
  messages: document.getElementById("messages"),
  messageForm: document.getElementById("messageForm"),
  messageInput: document.getElementById("messageInput"),
  sendButton: document.getElementById("sendButton"),
  charCount: document.getElementById("charCount"),
  modelModal: document.getElementById("modelModal"),
  modelLoading: document.getElementById("modelLoading"),
  modelList: document.getElementById("modelList"),
  confirmModelButton: document.getElementById("confirmModelButton"),
  toast: document.getElementById("toast"),
};

if (window.marked) {
  // marked v12 不再支持 highlight 选项，语法高亮在 enhanceCodeBlocks 中通过 highlight.js 完成。
  marked.setOptions({
    breaks: true,
    gfm: true,
  });
}

document.addEventListener("DOMContentLoaded", () => {
  bindEvents();
  refreshSessions();
});

function bindEvents() {
  document.getElementById("newChatTopButton").addEventListener("click", openModelModal);
  document.getElementById("newChatWelcomeButton").addEventListener("click", openModelModal);
  document.getElementById("closeModelModalButton").addEventListener("click", closeModelModal);
  document.getElementById("cancelModelButton").addEventListener("click", closeModelModal);
  els.confirmModelButton.addEventListener("click", createSessionFromSelectedModel);

  els.modelModal.addEventListener("click", (event) => {
    if (event.target === els.modelModal) {
      closeModelModal();
    }
  });

  els.messageForm.addEventListener("submit", (event) => {
    event.preventDefault();
    sendMessage();
  });

  els.messageInput.addEventListener("input", () => {
    updateCharCount();
    autoResizeTextarea();
  });

  els.messageInput.addEventListener("keydown", (event) => {
    if (event.key === "Enter" && !event.shiftKey) {
      event.preventDefault();
      sendMessage();
    }
  });

  document.addEventListener("click", (event) => {
    if (!event.target.closest(".session-menu-button") && !event.target.closest(".delete-popover")) {
      closeAllDeletePopovers();
    }
  });
}

async function apiRequest(path, options = {}) {
  const response = await fetch(`${API_BASE_URL}${path}`, {
    headers: {
      "Content-Type": "application/json",
      ...(options.headers || {}),
    },
    ...options,
  });

  if (!response.ok) {
    throw new Error(`请求失败：HTTP ${response.status}`);
  }

  return response.json();
}

async function refreshSessions() {
  els.sessionStatus.textContent = "正在加载会话...";
  try {
    const result = await apiRequest("/api/sessions");
    if (!result.success) {
      throw new Error(result.message || "获取会话列表失败");
    }
    state.sessions = Array.isArray(result.data) ? result.data : [];
    renderSessions();
  } catch (error) {
    els.sessionStatus.textContent = "会话加载失败";
    showToast(error.message);
  }
}

function renderSessions() {
  els.sessionList.innerHTML = "";
  els.sessionStatus.textContent = state.sessions.length ? `共 ${state.sessions.length} 个历史会话` : "暂无历史会话";

  const sortedSessions = [...state.sessions].sort((a, b) => Number(b.updated_at || 0) - Number(a.updated_at || 0));
  sortedSessions.forEach((session) => {
    const item = document.createElement("div");
    item.role = "button";
    item.tabIndex = 0;
    item.className = `session-item${session.id === state.currentSessionId ? " active" : ""}`;
    item.dataset.sessionId = session.id;
    item.innerHTML = `
      <div class="session-time">${formatTime(session.updated_at || session.created_at)}</div>
      <div class="session-title">${escapeHtml(session.first_user_message || "新的对话")}</div>
      <div class="session-meta">
        <span class="session-model">${escapeHtml(session.model || "未知模型")}</span>
        <span>${Number(session.message_count || 0)} 条消息</span>
      </div>
      <button class="session-menu-button" type="button" aria-label="打开会话菜单">...</button>
    `;

    item.addEventListener("click", () => selectSession(session));
    item.addEventListener("keydown", (event) => {
      if (event.key === "Enter" || event.key === " ") {
        event.preventDefault();
        selectSession(session);
      }
    });
    item.querySelector(".session-menu-button").addEventListener("click", (event) => {
      event.stopPropagation();
      toggleDeletePopover(item, session.id);
    });
    els.sessionList.appendChild(item);
  });
}

function toggleDeletePopover(item, sessionId) {
  const existed = item.querySelector(".delete-popover");
  closeAllDeletePopovers();
  if (existed) {
    return;
  }

  const popover = document.createElement("div");
  popover.className = "delete-popover";
  popover.innerHTML = '<button type="button">删除</button>';
  popover.querySelector("button").addEventListener("click", (event) => {
    event.stopPropagation();
    deleteSession(sessionId);
  });
  item.appendChild(popover);
}

function closeAllDeletePopovers() {
  document.querySelectorAll(".delete-popover").forEach((popover) => popover.remove());
}

async function deleteSession(sessionId) {
  if (!window.confirm("确认删除该会话吗？删除后无法恢复。")) {
    return;
  }

  try {
    const result = await apiRequest(`/api/session/${encodeURIComponent(sessionId)}`, { method: "DELETE" });
    if (!result.success) {
      throw new Error(result.message || "删除会话失败");
    }

    state.sessions = state.sessions.filter((session) => session.id !== sessionId);
    if (state.currentSessionId === sessionId) {
      state.currentSessionId = "";
      state.currentModel = "";
      showWelcome();
    }
    renderSessions();
    showToast("会话已删除");
  } catch (error) {
    showToast(error.message);
  }
}

async function selectSession(session) {
  if (state.isSending) {
    showToast("当前消息正在回复中，请稍后再切换会话");
    return;
  }

  state.currentSessionId = session.id;
  state.currentModel = session.model || "";
  showConversation();
  renderSessions();

  els.messages.innerHTML = '<div class="loading-card">正在加载历史消息...</div>';
  try {
    const result = await apiRequest(`/api/session/${encodeURIComponent(session.id)}/history`);
    if (!result.success) {
      throw new Error(result.message || "获取会话历史失败");
    }

    els.messages.innerHTML = "";
    const messages = Array.isArray(result.data) ? result.data : [];
    messages.forEach((message) => {
      appendMessage(message.role === "user" ? "user" : "assistant", message.content || "", message.timestamp);
    });
    scrollMessagesToBottom();
  } catch (error) {
    els.messages.innerHTML = "";
    showToast(error.message);
  }
}

async function openModelModal() {
  els.modelModal.classList.remove("hidden");
  els.modelList.innerHTML = "";
  els.modelLoading.classList.remove("hidden");
  els.modelLoading.textContent = "正在获取模型列表...";
  els.confirmModelButton.disabled = true;

  try {
    const result = await apiRequest("/api/models");
    if (!result.success) {
      throw new Error(result.message || "获取模型列表失败");
    }
    state.models = Array.isArray(result.data) ? result.data : [];
    renderModelOptions();
  } catch (error) {
    els.modelLoading.textContent = error.message;
  }
}

function closeModelModal() {
  els.modelModal.classList.add("hidden");
}

function renderModelOptions() {
  els.modelLoading.classList.add("hidden");
  els.modelList.innerHTML = "";

  if (!state.models.length) {
    els.modelList.innerHTML = '<div class="empty-card">暂无可用模型</div>';
    return;
  }

  state.models.forEach((model, index) => {
    const label = document.createElement("label");
    label.className = "model-option";
    label.innerHTML = `
      <input type="radio" name="chatModel" value="${escapeHtml(model.name)}" ${index === 0 ? "checked" : ""}>
      <span>
        <p class="model-name">${escapeHtml(model.name || "未命名模型")}</p>
        <p class="model-desc">${escapeHtml(model.desc || "暂无模型描述")}</p>
      </span>
    `;
    label.querySelector("input").addEventListener("change", () => {
      els.confirmModelButton.disabled = false;
    });
    els.modelList.appendChild(label);
  });
  els.confirmModelButton.disabled = false;
}

async function createSessionFromSelectedModel() {
  const selected = document.querySelector('input[name="chatModel"]:checked');
  if (!selected) {
    showToast("请先选择一个模型");
    return;
  }

  els.confirmModelButton.disabled = true;
  try {
    const result = await apiRequest("/api/session", {
      method: "POST",
      body: JSON.stringify({ model: selected.value }),
    });
    if (!result.success) {
      throw new Error(result.message || "创建会话失败");
    }

    const sessionId = result.data?.session_id;
    const model = result.data?.model || selected.value;
    if (!sessionId) {
      throw new Error("服务器未返回会话ID");
    }

    const newSession = {
      id: sessionId,
      model,
      created_at: Math.floor(Date.now() / 1000),
      updated_at: Math.floor(Date.now() / 1000),
      message_count: 0,
      first_user_message: "新的对话",
    };
    state.sessions = [newSession, ...state.sessions.filter((session) => session.id !== sessionId)];
    state.currentSessionId = sessionId;
    state.currentModel = model;
    closeModelModal();
    showConversation();
    els.messages.innerHTML = "";
    renderSessions();
    showToast("新会话已创建");
    els.messageInput.focus();
  } catch (error) {
    showToast(error.message);
  } finally {
    els.confirmModelButton.disabled = false;
  }
}

async function sendMessage() {
  const content = els.messageInput.value.trim();
  if (!content || state.isSending) {
    return;
  }
  if (!state.currentSessionId) {
    showToast("请先创建或选择一个会话");
    return;
  }
  if (content.length > MAX_MESSAGE_LENGTH) {
    showToast("消息长度不能超过2000字");
    return;
  }

  state.isSending = true;
  setComposerEnabled(false);

  appendMessage("user", content, Date.now());
  updateLocalSessionAfterUserMessage(content);
  els.messageInput.value = "";
  updateCharCount();
  autoResizeTextarea();

  const assistantMessage = appendMessage("assistant", "", Date.now());
  let assistantContent = "";

  try {
    const response = await fetch(`${API_BASE_URL}/api/message/async`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        session_id: state.currentSessionId,
        message: content,
      }),
    });

    if (!response.ok || !response.body) {
      throw new Error(`消息发送失败：HTTP ${response.status}`);
    }

    await readSseStream(response.body, (chunk) => {
      assistantContent += chunk;
      updateMessageContent(assistantMessage, assistantContent);
    });

    if (!assistantContent.trim()) {
      updateMessageContent(assistantMessage, "（服务器未返回内容）");
    }
  } catch (error) {
    updateMessageContent(assistantMessage, `发送失败：${error.message}`);
    showToast(error.message);
  } finally {
    state.isSending = false;
    setComposerEnabled(true);
    els.messageInput.focus();
    refreshSessions();
  }
}

async function readSseStream(body, onMessage) {
  const reader = body.getReader();
  const decoder = new TextDecoder("utf-8");
  let buffer = "";

  while (true) {
    const { done, value } = await reader.read();
    if (done) {
      break;
    }

    buffer += decoder.decode(value, { stream: true });
    const events = buffer.split(/\r?\n\r?\n/);
    buffer = events.pop() || "";

    for (const eventText of events) {
      const payload = parseSsePayload(eventText);
      if (payload === null) {
        continue;
      }
      if (payload.done) {
        return;
      }
      if (payload.error) {
        throw new Error(payload.text || "服务器返回错误");
      }
      if (payload.text) {
        onMessage(payload.text);
      }
    }
  }

  const tail = parseSsePayload(buffer);
  if (tail && !tail.done && tail.text) {
    onMessage(tail.text);
  }
}

function parseSsePayload(eventText) {
  const lines = eventText.split(/\r?\n/);
  let isError = false;
  const dataLines = [];

  for (const line of lines) {
    if (line.startsWith("event:")) {
      if (line.slice(6).trim() === "error") {
        isError = true;
      }
      continue;
    }
    if (line.startsWith("data:")) {
      dataLines.push(line.replace(/^data:\s?/, ""));
    }
  }

  if (!dataLines.length) {
    return null;
  }

  let done = false;
  const decoded = dataLines.map((raw) => {
    if (raw.trim() === "[DONE]") {
      done = true;
      return "";
    }
    return decodeSseChunk(raw);
  });

  return { done, error: isError, text: decoded.join("") };
}

function decodeSseChunk(raw) {
  // 后端使用 Json::valueToQuotedString 把每个增量包成带引号、含 \uXXXX 转义的 JSON 字符串
  try {
    const parsed = JSON.parse(raw);
    return typeof parsed === "string" ? parsed : String(parsed);
  } catch {
    return raw;
  }
}

function appendMessage(role, content, timestamp) {
  const row = document.createElement("div");
  row.className = `message-row ${role}`;

  const card = document.createElement("div");
  card.className = "message-card";

  const bubble = document.createElement("div");
  bubble.className = "message-bubble";

  const time = document.createElement("div");
  time.className = "message-time";
  time.textContent = formatTime(timestamp || Date.now());

  card.appendChild(bubble);
  card.appendChild(time);
  row.appendChild(card);
  els.messages.appendChild(row);

  updateMessageContent(row, content);
  return row;
}

function updateMessageContent(row, content) {
  const bubble = row.querySelector(".message-bubble");
  const rawHtml = window.marked
    ? marked.parse(normalizeCjkEmphasis(content || " "))
    : escapeHtml(content || " ").replace(/\n/g, "<br>");
  const safeHtml = window.DOMPurify ? DOMPurify.sanitize(rawHtml) : rawHtml;
  bubble.innerHTML = safeHtml;
  enhanceTables(bubble);
  enhanceCodeBlocks(bubble);
  scrollMessagesToBottom();
}

// CommonMark 的强调分隔规则在 ** 紧贴中文全角标点时可能识别失败。
// 在非代码片段中先把加粗语法转换成 HTML，确保中文、英文和全角标点混排时稳定加粗。
function normalizeCjkEmphasis(text) {
  const segments = text.split(/(```[\s\S]*?(?:```|$)|`[^`\n]*(?:`|$))/g);
  return segments
    .map((segment, index) => {
      if (index % 2 === 1) {
        return segment;
      }
      return normalizeStrongDelimiters(segment);
    })
    .join("");
}

function normalizeStrongDelimiters(text) {
  return text
    .replace(/(^|[^\w*])\*\*(?=\S)([^\s*](?:[\s\S]*?[^\s*])?)\*\*(?=$|[^\w*])/g, "$1<strong>$2</strong>")
    .replace(/(^|[^\w_])__(?=\S)([^\s_](?:[\s\S]*?[^\s_])?)__(?=$|[^\w_])/g, "$1<strong>$2</strong>");
}

function enhanceTables(scope) {
  scope.querySelectorAll("table").forEach((table) => {
    if (table.parentElement?.classList.contains("table-scroll")) {
      return;
    }
    const wrapper = document.createElement("div");
    wrapper.className = "table-scroll";
    table.parentNode.insertBefore(wrapper, table);
    wrapper.appendChild(table);
  });
}

function enhanceCodeBlocks(scope) {
  scope.querySelectorAll("pre code").forEach((code) => {
    if (window.hljs && typeof hljs.highlightElement === "function") {
      hljs.highlightElement(code);
    }
    const pre = code.parentElement;
    if (pre.querySelector(".copy-code-button")) {
      return;
    }
    const button = document.createElement("button");
    button.type = "button";
    button.className = "copy-code-button";
    button.textContent = "复制";
    button.addEventListener("click", async () => {
      const text = code.textContent.replace(/\u200b/g, "");
      const ok = await copyTextToClipboard(text).catch(() => false);
      handleCopyResult(ok, button);
    });
    pre.appendChild(button);
  });
}

// navigator.clipboard 仅在安全上下文(HTTPS/localhost)可用，
// HTTP/IP 访问时使用 textarea + execCommand 兜底。
async function copyTextToClipboard(text) {
  if (navigator.clipboard && window.isSecureContext) {
    try {
      await navigator.clipboard.writeText(text);
      return true;
    } catch {
      // 安全上下文下仍失败时，继续走同步兜底方案
    }
  }

  return copyTextWithExecCommand(text);
}

function copyTextWithExecCommand(text) {
  const activeElement = document.activeElement;
  const selection = document.getSelection();
  const savedRanges = [];
  const textarea = document.createElement("textarea");

  try {
    if (selection) {
      for (let index = 0; index < selection.rangeCount; index += 1) {
        savedRanges.push(selection.getRangeAt(index).cloneRange());
      }
    }

    textarea.value = text;
    textarea.setAttribute("readonly", "");
    textarea.setAttribute("aria-hidden", "true");
    textarea.style.position = "fixed";
    textarea.style.top = "50%";
    textarea.style.left = "50%";
    textarea.style.width = "2px";
    textarea.style.height = "2px";
    textarea.style.padding = "0";
    textarea.style.border = "0";
    textarea.style.opacity = "0";
    textarea.style.pointerEvents = "none";
    textarea.style.zIndex = "-1";
    document.body.appendChild(textarea);
    textarea.focus();
    textarea.select();
    textarea.setSelectionRange(0, textarea.value.length);

    return document.execCommand("copy");
  } catch {
    return false;
  } finally {
    if (textarea.parentNode) {
      textarea.parentNode.removeChild(textarea);
    }
    if (activeElement && typeof activeElement.focus === "function") {
      try {
        activeElement.focus({ preventScroll: true });
      } catch {
        activeElement.focus();
      }
    }
    if (selection) {
      try {
        selection.removeAllRanges();
        savedRanges.forEach((range) => selection.addRange(range));
      } catch {
        selection.removeAllRanges();
      }
    }
  }
}

function handleCopyResult(ok, button) {
  if (ok) {
    button.textContent = "已复制";
    setTimeout(() => {
      button.textContent = "复制";
    }, 1400);
    return;
  }
  showToast("复制失败，请手动复制");
}

function updateLocalSessionAfterUserMessage(content) {
  const now = Math.floor(Date.now() / 1000);
  const existing = state.sessions.find((session) => session.id === state.currentSessionId);
  if (existing) {
    existing.updated_at = now;
    existing.message_count = Number(existing.message_count || 0) + 1;
    if (!existing.first_user_message || existing.first_user_message === "新的对话") {
      existing.first_user_message = content;
    }
  }
  renderSessions();
}

function showConversation() {
  els.welcomePanel.classList.add("hidden");
  els.conversationPanel.classList.remove("hidden");
  els.currentModelName.textContent = state.currentModel || "未知模型";
  els.currentSessionId.textContent = state.currentSessionId ? `Session: ${state.currentSessionId}` : "";
}

function showWelcome() {
  els.conversationPanel.classList.add("hidden");
  els.welcomePanel.classList.remove("hidden");
  els.messages.innerHTML = "";
}

function setComposerEnabled(enabled) {
  els.messageInput.disabled = !enabled;
  els.sendButton.disabled = !enabled;
  els.sendButton.textContent = enabled ? "发送" : "回复中";
}

function updateCharCount() {
  els.charCount.textContent = String(els.messageInput.value.length);
}

function autoResizeTextarea() {
  els.messageInput.style.height = "auto";
  els.messageInput.style.height = `${Math.min(els.messageInput.scrollHeight, 160)}px`;
}

function scrollMessagesToBottom() {
  els.messages.scrollTop = els.messages.scrollHeight;
}

function formatTime(value) {
  const numeric = Number(value);
  const date = Number.isFinite(numeric)
    ? new Date(numeric < 10_000_000_000 ? numeric * 1000 : numeric)
    : new Date();
  return date.toLocaleString("zh-CN", {
    month: "2-digit",
    day: "2-digit",
    hour: "2-digit",
    minute: "2-digit",
  });
}

function escapeHtml(value) {
  return String(value ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&#039;");
}

function showToast(message) {
  window.clearTimeout(state.toastTimer);
  els.toast.textContent = message;
  els.toast.classList.remove("hidden");
  state.toastTimer = window.setTimeout(() => {
    els.toast.classList.add("hidden");
  }, 3200);
}
