import { quoteOrder, createOrder, getOrder, listMyOrders } from "./student-api.js";

const byId = (id) => document.getElementById(id);
const form = byId("order-form");
const submitButton = byId("place-order");
const trackForm = byId("track-form");
const refreshButton = byId("refresh-order");
const navigation = document.querySelectorAll("nav [data-view]");
const themeKey = "printora-theme";
const systemTheme = matchMedia("(prefers-color-scheme: dark)");
const printTypes = { document: "Document", presentation: "Presentation", poster: "Poster" };
const serviceNames = { color_printing: "Color Printing", binding: "Binding", lamination: "Lamination" };
const statuses = { pending: "Pending", printing: "Printing", ready: "Ready", completed: "Completed" };
const timelineSteps = [...byId("order-timeline").children];
const dateFormat = new Intl.DateTimeFormat("en", { dateStyle: "medium", timeStyle: "short" });
const refreshFormat = new Intl.DateTimeFormat("en", { timeStyle: "medium" });

let currentView = "overview";
let quoteTimer;
let quoteController;
let tracking;
let trackListController;
let trackOrders = [];
let recentController;
let recentOrders = [];
let toastTimer;
let submitting = false;
let confirmedOrder;

function storageRead(key) {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function storageWrite(key, value) {
  try {
    localStorage.setItem(key, value);
  } catch {
    // The portal still works when browser storage is unavailable.
  }
}

let themePreference = storageRead(themeKey);

function applyTheme() {
  const dark = themePreference === "dark" || (themePreference !== "light" && systemTheme.matches);
  document.documentElement.dataset.theme = dark ? "dark" : "light";
  byId("theme-label").textContent = dark ? "Light mode" : "Dark mode";
  byId("theme-toggle").setAttribute("aria-label", dark ? "Switch to light theme" : "Switch to dark theme");
  byId("theme-icon").setAttribute("href", dark ? "./icons.svg#sun" : "./icons.svg#moon");
}

byId("theme-toggle").addEventListener("click", () => {
  themePreference = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
  storageWrite(themeKey, themePreference);
  applyTheme();
});
systemTheme.addEventListener("change", applyTheme);
applyTheme();

function setFeedback(id, message, error = false) {
  const element = byId(id);
  if (element.textContent !== message) element.textContent = message;
  element.classList.toggle("error", error);
}

function showToast(message, error = false) {
  const toast = byId("portal-toast");
  clearTimeout(toastTimer);
  toast.textContent = message;
  toast.classList.toggle("error", error);
  toastTimer = setTimeout(() => { toast.textContent = ""; }, 4500);
}

function money(piastres) {
  return `${(piastres / 100).toFixed(2)} EGP`;
}

function serviceList(services) {
  return services.map((service) => serviceNames[service]).join(", ") || "None";
}

function renderBreakdown(quote, services) {
  const costs = quote.service_costs;
  const isAmount = (value) => Number.isSafeInteger(value) && value >= 0;
  if (!isAmount(quote.total_piastres) || !isAmount(quote.base_piastres) ||
      !Array.isArray(costs) || costs.length !== services.length ||
      !costs.every((line, index) => line?.service === services[index] && isAmount(line.cost_piastres))) {
    throw new Error("The server did not return a complete quote. Restart Printora with the latest build and try again.");
  }

  const lines = [["Base printing", quote.base_piastres],
    ...costs.map(({ service, cost_piastres }) => [serviceNames[service], cost_piastres])];
  const breakdown = byId("quote-breakdown");
  breakdown.replaceChildren();
  for (const [label, price] of lines) {
    const row = document.createElement("div");
    const term = document.createElement("dt");
    const amount = document.createElement("dd");
    term.textContent = label;
    amount.textContent = money(price);
    row.append(term, amount);
    breakdown.append(row);
  }
  breakdown.hidden = false;
}

function quoteInput() {
  const values = new FormData(form);
  return {
    type: values.get("type"),
    pages: form.elements.pages.valueAsNumber,
    copies: form.elements.copies.valueAsNumber,
    services: values.getAll("services"),
  };
}

function quantitiesAreValid() {
  return form.elements.pages.validity.valid && form.elements.copies.validity.valid;
}

function cancelQuote() {
  clearTimeout(quoteTimer);
  quoteController?.abort();
}

function scheduleQuote() {
  cancelQuote();
  if (currentView !== "new-order" || form.hidden) return;

  const input = quoteInput();
  byId("summary-type").textContent = printTypes[input.type];
  byId("summary-page-count").textContent = form.elements.pages.validity.valid ? input.pages : "—";
  byId("summary-copy-count").textContent = form.elements.copies.validity.valid ? input.copies : "—";
  byId("summary-pages").textContent = quantitiesAreValid()
    ? (input.pages * input.copies).toLocaleString("en") : "—";
  byId("quote-breakdown").hidden = true;
  byId("quote-breakdown").replaceChildren();
  byId("quote-price").textContent = "";
  byId("quote-feedback").classList.remove("loading");
  if (!quantitiesAreValid()) {
    setFeedback("quote-feedback", "Enter 1–1,000 pages and 1–100 copies as whole numbers.", true);
    return;
  }

  setFeedback("quote-feedback", "Updating quote…");
  byId("quote-feedback").classList.add("loading");
  const controller = new AbortController();
  quoteController = controller;
  quoteTimer = setTimeout(async () => {
    try {
      const quote = await quoteOrder(input, controller.signal);
      if (controller.signal.aborted) return;
      renderBreakdown(quote, input.services);
      byId("quote-price").textContent = money(quote.total_piastres);
      setFeedback("quote-feedback", "");
    } catch (error) {
      if (!controller.signal.aborted) {
        setFeedback("quote-feedback", error.message, true);
        if (error.network) showToast(error.message, true);
      }
    } finally {
      if (!controller.signal.aborted) byId("quote-feedback").classList.remove("loading");
    }
  }, 250);
}

form.addEventListener("input", (event) => {
  if (["type", "pages", "copies", "services"].includes(event.target.name)) scheduleQuote();
  if (event.target.name === "title") event.target.setCustomValidity("");
  setFeedback("order-error", "");
});

function validateText(field, label, limit) {
  const text = field.value.trim();
  if (!text) {
    field.setCustomValidity(`Enter a ${label}.`);
  } else if (new TextEncoder().encode(text).length > limit) {
    field.setCustomValidity(`The ${label} is too long. Shorten it and try again.`);
  }
  return text;
}

function statusBadge(status) {
  const badge = document.createElement("span");
  badge.className = "printora-badge";
  badge.dataset.status = status;
  badge.textContent = statuses[status];
  return badge;
}

function showOrderDetails(container, order, confirmation = false) {
  const fields = [
    ["Order ID", order.id], ["Status", statusBadge(order.status)], ["Total", money(order.total_piastres)],
    ["Student", order.student_name], ["Title", order.title], ["Print type", printTypes[order.type]],
    ["Pages", order.pages], ["Copies", order.copies], ["Services", serviceList(order.services)],
    ["Urgent", order.urgent ? "Yes" : "No"], ["Placed", dateFormat.format(new Date(order.created_at))],
  ];
  const list = document.createElement("dl");
  list.className = "details-list";
  for (const [label, value] of (confirmation ? fields.slice(3) : fields)) {
    const row = document.createElement("div");
    const term = document.createElement("dt");
    const description = document.createElement("dd");
    term.textContent = label;
    description.append(value);
    row.append(term, description);
    list.append(row);
  }
  container.replaceChildren(list);
}

function renderConfirmation(order) {
  byId("saved-order-id").textContent = order.id;
  byId("saved-order-status").replaceChildren(statusBadge(order.status));
  byId("receipt-total").textContent = money(order.total_piastres);
  showOrderDetails(byId("confirmation-details"), order, true);
}

form.addEventListener("submit", async (event) => {
  event.preventDefault();
  if (submitting) return;

  const title = validateText(form.elements.title, "title", 200);
  if (!form.reportValidity()) return;

  const data = {
    title,
    ...quoteInput(),
    urgent: form.elements.urgent.checked,
  };
  submitting = true;
  submitButton.disabled = true;
  submitButton.firstChild.textContent = "Placing order…";
  setFeedback("order-error", "");
  try {
    confirmedOrder = await createOrder(data);
    cancelQuote();
    renderConfirmation(confirmedOrder);
    form.hidden = true;
    byId("order-confirmation").hidden = false;
    if (currentView === "new-order") byId("confirmation-heading").focus();
    if (currentView === "recent-orders") showRecentOrders();
    showToast(`Order ${confirmedOrder.id} was created.`);
  } catch (error) {
    setFeedback("order-error", error.message, true);
    if (error.network) showToast(error.message, true);
  } finally {
    submitting = false;
    submitButton.disabled = false;
    submitButton.firstChild.textContent = "Place Order";
  }
});

byId("copy-id").addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(confirmedOrder.id);
    setFeedback("copy-feedback", "");
    showToast("Order ID copied.");
  } catch {
    setFeedback("copy-feedback", "Copy unavailable. Select the order ID above to copy it manually.", true);
  }
});

byId("print-receipt").addEventListener("click", async (event) => {
  const button = event.currentTarget;
  const savedOrder = confirmedOrder;
  if (!savedOrder || button.disabled) return;
  button.disabled = true;
  setFeedback("receipt-feedback", "Checking the current order status…");
  try {
    const currentOrder = await getOrder(savedOrder.id);
    setFeedback("receipt-feedback", "");
    if (confirmedOrder !== savedOrder || currentView !== "new-order" || !form.hidden) return;
    confirmedOrder = currentOrder;
    renderConfirmation(currentOrder);
    window.print();
  } catch (error) {
    setFeedback("receipt-feedback", `Could not prepare the receipt. ${error.message}`, true);
  } finally {
    button.disabled = false;
  }
});

byId("create-another").addEventListener("click", () => {
  confirmedOrder = undefined;
  form.reset();
  setFeedback("copy-feedback", "");
  setFeedback("receipt-feedback", "");
  byId("order-confirmation").hidden = true;
  form.hidden = false;
  scheduleQuote();
  form.elements.title.focus();
});

function openTracking(id) {
  if (location.hash !== "#track-order") location.hash = "track-order";
  if (currentView !== "track-order") showView("track-order");
  startTracking(id);
}

byId("track-created").addEventListener("click", () => openTracking(confirmedOrder.id));

function stopTracking() {
  if (!tracking) return;
  clearTimeout(tracking.timer);
  tracking.controller.abort();
  tracking = undefined;
  refreshButton.disabled = true;
}

function startTracking(id) {
  stopTracking();
  byId("track-result").hidden = true;
  const session = { id, controller: new AbortController(), loading: false, completed: false, missing: false };
  tracking = session;
  refreshTracking(session, true);
}

async function refreshTracking(session, manual = false) {
  if (session !== tracking || session.loading) return;
  clearTimeout(session.timer);
  session.loading = true;
  refreshButton.disabled = true;
  if (manual) setFeedback("track-feedback", "Looking up your order…");

  try {
    const order = await getOrder(session.id, session.controller.signal);
    if (session !== tracking) return;
    session.completed = order.status === "completed";
    session.missing = false;
    const position = byId("queue-position");
    position.hidden = !order.queue_position;
    position.textContent = order.queue_position ? "Queue position: " + order.queue_position + " · Pending orders ahead: " + (order.queue_position - 1) : "";
    const refreshedAt = new Date();
    const lastRefresh = byId("last-refresh");
    lastRefresh.dateTime = refreshedAt.toISOString();
    lastRefresh.textContent = refreshFormat.format(refreshedAt);

    if (session.status !== order.status || byId("track-result").hidden) {
      const index = timelineSteps.findIndex((step) => step.dataset.status === order.status);
      timelineSteps.forEach((step, position) => {
        step.classList.toggle("done", position < index);
        step.firstElementChild.textContent = position < index ? "✓" : position + 1;
        if (position === index) step.setAttribute("aria-current", "step");
        else step.removeAttribute("aria-current");
      });
      session.status = order.status;
      byId("tracking-status").replaceChildren(statusBadge(order.status));
      showOrderDetails(byId("tracked-details"), order);
    }
    const result = byId("track-result");
    const firstResult = result.hidden;
    const heading = byId("track-result-heading");
    heading.textContent = order.id;
    result.hidden = false;
    if (firstResult) heading.focus();
    const trackedOrder = trackOrders.find((item) => item.id === order.id);
    if (trackedOrder && trackedOrder.status !== order.status) {
      trackedOrder.status = order.status;
      byId("track-list").querySelector('[data-order-id="' + order.id + '"]')?.cells[3]
        .replaceChildren(statusBadge(order.status));
    }
    setFeedback("track-feedback", "");
  } catch (error) {
    if (session !== tracking) return;
    session.missing = error.status === 404;
    if (session.missing) byId("track-result").hidden = true;
    const message = session.missing
      ? "Order not found. Check the ID on your confirmation and try again."
      : error.message;
    if (error.network && byId("track-feedback").textContent !== message) showToast(message, true);
    setFeedback("track-feedback", message, true);
  } finally {
    if (session === tracking) {
      session.loading = false;
      refreshButton.disabled = false;
      if (!session.completed && !session.missing) {
        session.timer = setTimeout(() => refreshTracking(session), 3000);
      }
    }
  }
}

trackForm.addEventListener("submit", (event) => {
  event.preventDefault();
  const id = trackForm.elements.order_id.value.trim().toUpperCase();
  if (!id) {
    setFeedback("track-feedback", "Enter your order ID.", true);
    return;
  }
  startTracking(id);
});

refreshButton.addEventListener("click", () => {
  if (tracking) refreshTracking(tracking, true);
});

function orderRow(order, showTotal = false) {
  const row = document.createElement("tr");
  row.dataset.orderId = order.id;
  const button = document.createElement("button");
  button.type = "button";
  button.className = "printora-button secondary";
  button.textContent = "Track";
  button.setAttribute("aria-label", "Track " + order.id);
  button.addEventListener("click", () => openTracking(order.id));
  const values = [order.id, order.title, dateFormat.format(new Date(order.created_at)), statusBadge(order.status)];
  if (showTotal) values.push(money(order.total_piastres));
  for (const value of [...values, button]) row.insertCell().append(value);
  return row;
}

function renderTrackOrders() {
  const query = trackForm.elements.order_id.value.trim().toUpperCase();
  const matches = trackOrders.filter((order) => order.id.toUpperCase().includes(query));
  byId("track-list").replaceChildren(...matches.map((order) => orderRow(order)));
  byId("track-table-wrap").hidden = !matches.length;
  const message = !trackOrders.length ? "You have not placed any orders yet."
    : !matches.length ? "No orders match this ID." : "";
  setFeedback("track-list-feedback", message);
}

async function loadTrackOrders() {
  trackListController?.abort();
  const controller = new AbortController();
  trackListController = controller;
  trackOrders = [];
  byId("track-list").replaceChildren();
  byId("track-table-wrap").hidden = true;
  setFeedback("track-list-feedback", "Loading your orders…");
  try {
    const response = await listMyOrders(controller.signal);
    if (controller.signal.aborted) return;
    trackOrders = response.orders;
    renderTrackOrders();
  } catch (error) {
    if (!controller.signal.aborted) setFeedback("track-list-feedback", error.message, true);
  }
}

trackForm.elements.order_id.addEventListener("input", () => {
  if (trackOrders.length) renderTrackOrders();
});

async function showRecentOrders() {
  recentController?.abort();
  const controller = new AbortController();
  recentController = controller;
  recentOrders = [];
  byId("recent-list").replaceChildren();
  byId("recent-table-wrap").hidden = true;
  byId("recent-search").disabled = true;
  byId("recent-status").disabled = true;
  setFeedback("recent-empty", "");
  setFeedback("recent-feedback", "Loading your orders…");
  try {
    const response = await listMyOrders(controller.signal);
    if (controller.signal.aborted) return;
    recentOrders = response.orders;
    setFeedback("recent-feedback", recentOrders.length ? "" : "You have not placed any orders yet.");
  } catch (error) {
    if (!controller.signal.aborted) {
      setFeedback("recent-feedback", error.message, true);
      if (error.network) showToast(error.message, true);
    }
    return;
  }

  byId("recent-search").disabled = !recentOrders.length;
  byId("recent-status").disabled = !recentOrders.length;
  renderRecentOrders();
}

function renderRecentOrders() {
  const query = byId("recent-search").value.trim().toLowerCase();
  const status = byId("recent-status").value;
  const list = byId("recent-list");
  list.replaceChildren();
  const matches = recentOrders.filter((order) => (!status || order.status === status) &&
    (order.id.toLowerCase().includes(query) || order.title.toLowerCase().includes(query)));
  byId("recent-table-wrap").hidden = !matches.length;
  setFeedback("recent-empty", recentOrders.length && !matches.length ? "No orders match your search and status filter." : "");

  for (const order of matches) list.append(orderRow(order, true));
}

byId("recent-search").addEventListener("input", renderRecentOrders);
byId("recent-status").addEventListener("change", renderRecentOrders);

function showView(view) {
  if (view === currentView) return;
  currentView = view;
  for (const link of navigation) {
    const selected = link.dataset.view === view;
    byId(`view-${link.dataset.view}`).hidden = !selected;
    if (selected) {
      link.setAttribute("aria-current", "page");
      byId("current-view").textContent = view === "notifications" ? "Notifications" : link.textContent.trim();
    } else {
      link.removeAttribute("aria-current");
    }
  }

  if (view !== "track-order") {
    trackListController?.abort();
    stopTracking();
  }
  if (view !== "recent-orders") recentController?.abort();
  if (view !== "new-order") cancelQuote();

  if (view === "new-order") scheduleQuote();
  if (view === "recent-orders") showRecentOrders();
  if (view === "overview") loadOverview();
  if (view === "profile") loadProfile();
  if (view === "notifications") loadNotifications();
  if (view === "track-order") {
    trackForm.reset();
    byId("track-result").hidden = true;
    setFeedback("track-feedback", "");
    loadTrackOrders();
  }
  byId("current-view").focus({ preventScroll: true });
  window.scrollTo(0, 0);
}

function readLocation() {
  const view = location.hash.slice(1);
  if (!view) showView("overview");
  else if ([...navigation].some((link) => link.dataset.view === view)) showView(view);
}

async function studentData(path, method = "GET", body) {
  const headers = {};
  if (method !== "GET") headers["X-Printora-Request"] = "1";
  if (body) headers["Content-Type"] = "application/json";
  const response = await fetch(path, {cache:"no-store", method, headers, body:JSON.stringify(body)});
  if (response.status === 401) location.replace("/");
  const result = await response.json();
  if (!response.ok) throw new Error(result.error || "Request failed.");
  return result;
}

function detailList(target, fields) {
  target.replaceChildren(...fields.map(([label,value]) => {
    const row = document.createElement("div");
    const term = document.createElement("dt");
    const detail = document.createElement("dd");
    term.textContent = label;
    detail.textContent = value;
    row.append(term,detail);
    return row;
  }));
}

async function loadOverview() {
  try {
    const [user, history, activity] = await Promise.all([studentData("/api/auth/me"), listMyOrders(),studentData("/api/student/notifications")]);
    byId("student-welcome").textContent = "Welcome, " + user.full_name;
    byId("student-campus-summary").textContent = user.campus + " · " + user.faculty;
    detailList(byId("student-totals"),[["Total orders",history.orders.length],
      ["Active orders",history.orders.filter(order => ["pending","printing"].includes(order.status)).length],
      ["Ready for pickup",history.orders.filter(order => order.status === "ready").length],
      ["Completed",history.orders.filter(order => order.status === "completed").length]]);
    const { noticeItem, empty } = window.PrintoraActivity;
    byId("overview-notices").replaceChildren(...(activity.notifications.length
      ? activity.notifications.slice(0,4).map(notice => noticeItem(notice,notice.read)) : [empty()]));
    const list = byId("overview-orders");
    list.replaceChildren();
    for (const order of history.orders.slice(0,5)) {
      const entry = document.createElement("li");
      entry.className = "data-list-row";
      const identity = document.createElement("div");
      const title = document.createElement("strong");
      title.textContent = order.title;
      identity.append(title);
      const track = document.createElement("button");
      track.type = "button";
      track.className = "printora-button secondary";
      track.textContent = "Track";
      track.setAttribute("aria-label", "Track " + order.id);
      track.addEventListener("click",() => openTracking(order.id));
      entry.append(identity,statusBadge(order.status),track);
      list.append(entry);
    }
    if (!history.orders.length) {
      list.append(empty("No printing requests yet."));
    }
    setFeedback("overview-feedback","");
  } catch (error) { setFeedback("overview-feedback",error.message,true); }
}

async function loadProfile() {
  try {
    const user = await studentData("/api/auth/me");
    detailList(byId("student-profile"),[["Full name",user.full_name],["Username",user.username],
      ["Student ID",user.student_id],["Email",user.email],["Campus",user.campus],
      ["Faculty",user.faculty],["Account created",dateFormat.format(new Date(user.created_at))]]);
    setFeedback("profile-feedback","");
  } catch (error) { setFeedback("profile-feedback",error.message,true); }
}

const studentNotices = window.PrintoraActivity.notificationCenter(
  byId("view-notifications"), byId("notice-list"),
  async selection => {
    await studentData("/api/student/notifications/clear", "POST", selection);
    await loadNotifications();
    if (currentView === "overview") loadOverview();
  },
  message => setFeedback("notice-feedback",message,Boolean(message))
);

async function markNotice(id) {
  try {
    await studentData("/api/student/notifications/" + id + "/read","PATCH");
    await loadNotifications();
  } catch (error) { setFeedback("notice-feedback",error.message,true); }
}

let notificationRequest = 0;

async function loadNotifications() {
  const request = ++notificationRequest;
  try {
    const result = await studentData("/api/student/notifications");
    if (request !== notificationRequest) return;
    const badge = byId("notice-count");
    badge.textContent = result.unread_count;
    badge.hidden = !result.unread_count;
    badge.closest("a").setAttribute("aria-label","Notifications, " + result.unread_count + " unread");
    if (currentView !== "notifications") return;
    byId("read-all-notices").disabled = !result.unread_count;
    studentNotices.render(result.notifications, notice => markNotice(notice.id));
    setFeedback("notice-feedback","");
  } catch (error) {
    if (request === notificationRequest && currentView === "notifications") setFeedback("notice-feedback",error.message,true);
  }
}

byId("read-all-notices").addEventListener("click",() => markNotice("all"));
window.setInterval(() => { if (!document.hidden) loadNotifications(); },6000);
window.addEventListener("hashchange", readLocation);
history.scrollRestoration = "manual";
readLocation();
if (currentView === "new-order") scheduleQuote();
if (currentView === "overview") loadOverview();
loadNotifications();
