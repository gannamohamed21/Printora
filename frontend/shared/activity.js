(() => {
  const emptyMessage = "No notifications yet.";
  const timestamp = new Intl.DateTimeFormat("en", { dateStyle: "medium", timeStyle: "short" });

  function empty(message = emptyMessage) {
    const item = document.createElement("li");
    item.className = "data-list-empty";
    item.textContent = message;
    return item;
  }

  function noticeItem(notice, read, markRead) {
    const row = document.createElement("li");
    row.className = "notice-item";
    const message = document.createElement("strong");
    message.textContent = notice.message;
    const meta = document.createElement("small");
    if (notice.order_id) meta.append(notice.order_id);
    const date = new Date(notice.created_at);
    if (Number.isFinite(date.getTime())) {
      const time = document.createElement("time");
      time.dateTime = date.toISOString();
      time.textContent = timestamp.format(date);
      if (notice.order_id) meta.append(" · ");
      meta.append(time);
    }
    const state = document.createElement("span");
    state.className = "printora-badge notice-state";
    const setRead = value => {
      row.dataset.unread = String(!value);
      state.textContent = value ? "Read" : "Unread";
    };
    setRead(read);
    const content = document.createElement("div");
    content.className = "notice-content";
    content.append(message, meta);
    const actions = document.createElement("div");
    actions.className = "notice-actions";
    actions.append(state);
    row.append(content, actions);
    if (!read && markRead) {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "printora-button secondary";
      button.textContent = "Mark as read";
      button.addEventListener("click",() => markRead(() => { setRead(true); button.remove(); }));
      actions.append(button);
    }
    return row;
  }

  function notificationCenter(root, list, clear, onError) {
    const selectAll = root.querySelector("[data-notice-select-all]");
    const clearSelected = root.querySelector("[data-notice-clear-selected]");
    const clearAll = root.querySelector("[data-notice-clear-all]");
    const selected = new Set();
    let entries = [];
    let signature;
    let busy = false;

    function controls() {
      selectAll.disabled = busy || !entries.length;
      selectAll.checked = Boolean(entries.length && selected.size === entries.length);
      selectAll.indeterminate = Boolean(selected.size && !selectAll.checked);
      clearSelected.disabled = busy || !selected.size;
      clearAll.disabled = busy || !entries.length;
      for (const box of list.querySelectorAll("input[type=checkbox]")) {
        box.checked = selected.has(Number(box.value));
        box.disabled = busy;
      }
      for (const button of list.querySelectorAll(".notice-clear")) button.disabled = busy;
    }

    async function remove(ids) {
      if (busy) return;
      busy = true;
      controls();
      onError("");
      try {
        await clear(ids ? {ids} : {all:true});
      } catch (error) {
        onError(error.message);
      } finally {
        busy = false;
        controls();
      }
    }

    function render(notices, markRead) {
      const next = JSON.stringify(notices);
      if (next === signature) return;
      signature = next;
      entries = notices;
      const ids = new Set(notices.map(notice => notice.id));
      for (const id of selected) if (!ids.has(id)) selected.delete(id);
      const items = notices.map(notice => {
        const row = noticeItem(notice, notice.read, update => markRead(notice, update));
        row.classList.add("notice-selectable");
        const box = document.createElement("input");
        box.type = "checkbox";
        box.value = notice.id;
        box.setAttribute("aria-label", "Select notification: " + notice.message);
        box.addEventListener("change", () => {
          if (box.checked) selected.add(notice.id);
          else selected.delete(notice.id);
          controls();
        });
        row.prepend(box);

        const button = document.createElement("button");
        button.type = "button";
        button.className = "printora-button secondary notice-clear";
        button.textContent = "Clear";
        button.setAttribute("aria-label", "Clear notification: " + notice.message);
        button.addEventListener("click", () => remove([notice.id]));
        row.querySelector(".notice-actions").append(button);
        return row;
      });
      list.replaceChildren(...(items.length ? items : [empty()]));
      controls();
    }

    selectAll.addEventListener("change", () => {
      selected.clear();
      if (selectAll.checked) for (const notice of entries) selected.add(notice.id);
      controls();
    });
    clearSelected.addEventListener("click", () => {
      if (selected.size && window.confirm("Clear the selected notifications?")) remove([...selected]);
    });
    clearAll.addEventListener("click", () => {
      if (entries.length && window.confirm("Clear all notifications?")) remove();
    });
    controls();
    return {render};
  }

  window.PrintoraActivity = { empty, emptyMessage, noticeItem, notificationCenter };
})();
