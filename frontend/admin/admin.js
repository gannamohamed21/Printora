(() => {
  const api = window.PrintoraAdminAPI;
  const page = document.body.dataset.page;
  const $ = (selector, root = document) => root.querySelector(selector);

  function formatMoney(piastres) {
    const pounds = Number(piastres || 0) / 100;
    return `EGP ${pounds.toLocaleString('en-EG', {
      minimumFractionDigits: 2,
      maximumFractionDigits: 2
    })}`;
  }

  function formatDate(value, includeYear = false) {
    const date = new Date(value);
    if (Number.isNaN(date.valueOf())) return '—';
    return date.toLocaleString('en-EG', {
      day: '2-digit',
      month: 'short',
      year: includeYear ? 'numeric' : undefined,
      hour: '2-digit',
      minute: '2-digit'
    });
  }

  function titleCase(value) {
    return String(value || '')
      .replaceAll('_', ' ')
      .replace(/\b\w/g, letter => letter.toUpperCase());
  }

  function textCell(row, value, className = '') {
    const cell = document.createElement('td');
    cell.textContent = value == null ? '' : String(value);
    if (className) cell.className = className;
    row.append(cell);
    return cell;
  }

  function emptyRow(tableBody, columnCount, message) {
    const row = document.createElement('tr');
    const cell = document.createElement('td');
    cell.className = 'state-cell';
    cell.colSpan = columnCount;
    cell.textContent = message;
    row.append(cell);
    tableBody.replaceChildren(row);
  }

  function addPrintJob(cell, order) {
    const title = document.createElement('div');
    title.className = 'job-name';
    title.textContent = order.title;

    cell.append(title);
  }

  function addStatus(cell, status) {
    const badge = document.createElement('span');
    badge.className = `status-pill status-${status}`;
    badge.textContent = titleCase(status);

    const dot = document.createElement('i');
    dot.setAttribute('aria-hidden', 'true');
    badge.prepend(dot);
    cell.append(badge);
  }

  function addActionButton(cell, order, nextStatus, label, quiet = false) {
    const button = document.createElement('button');
    button.className = quiet
      ? 'button button-small button-quiet'
      : 'button button-small';
    button.textContent = label;
    button.dataset.action = nextStatus;
    button.dataset.id = order.id;
    cell.append(button);
  }

  function setConnection(isConnected) {
    const message = isConnected
      ? 'Connected'
      : 'Connection issue';
    const label = $('#connection-label');
    const sidebarLabel = $('#sidebar-connection');
    const sidebarDot = $('#sidebar-dot');

    if (label) {
      label.textContent = message;
      label.classList.toggle('offline', !isConnected);
    }
    if (sidebarLabel) sidebarLabel.textContent = message;
    if (sidebarDot) sidebarDot.classList.toggle('offline', !isConnected);
  }

  function showToast(message) {
    const toast = $('#toast');
    if (!toast) return;

    toast.textContent = message;
    toast.classList.add('visible');
    clearTimeout(showToast.timer);
    showToast.timer = setTimeout(() => toast.classList.remove('visible'), 3000);
  }

  // Overview: counts, recent orders, revenue and real Observer notifications.
  async function loadOverview() {
    const [stats, result] = await Promise.all([
      api.getStats(filters()),
      api.listOrders(filters()),
      getAdminUpdates()
    ]);

    const counts = {
      total: stats.total_orders,
      pending: stats.pending,
      printing: stats.printing,
      ready: stats.ready,
      completed: stats.completed
    };
    Object.entries(counts).forEach(([name, value]) => {
      const element = $(`#stat-${name}`);
      if (element) element.textContent = Number(value || 0).toLocaleString('en-EG');
    });

    const charts = $('#overview-charts');
    const activity = new Map();
    for (const order of result.orders) {
      const day = order.created_at.slice(0,10);
      activity.set(day,(activity.get(day)||0)+1);
    }
    charts.replaceChildren(statusChart(stats),
      chart('Order activity', [...activity].sort((a,b) => a[0].localeCompare(b[0])).slice(-7)));
    const revenue = $('#stat-revenue');
    if (revenue) revenue.textContent = formatMoney(stats.revenue_piastres);
    const pendingCount = $('#nav-pending');
    if (pendingCount) pendingCount.textContent = stats.pending;

    renderRecentOrders(result.orders);
  }

  function renderRecentOrders(orders) {
    const table = $('#recent-orders');
    if (!orders.length) return emptyRow(table, 5, 'No orders have been submitted yet.');

    const rows = orders.slice(0, 6).map(order => {
      const row = document.createElement('tr');
      textCell(row, order.id, 'mono');
      textCell(row, order.student_name);
      addPrintJob(textCell(row, ''), order);
      addStatus(textCell(row, ''), order.status);
      textCell(row, formatMoney(order.total_piastres), 'amount');
      return row;
    });
    table.replaceChildren(...rows);
  }

  const adminNoticePanel = $('#activity');
  const noticeFeedback = $('#admin-notice-feedback');
  const reportNoticeError = message => { noticeFeedback.textContent = message; };
  const adminNotices = adminNoticePanel && window.PrintoraActivity.notificationCenter(
    adminNoticePanel, $('#admin-notifications'),
    async selection => {
      await api.clearNotifications(selection);
      await getAdminUpdates();
    },
    reportNoticeError
  );

  async function markAdminNotices(selection) {
    reportNoticeError('');
    try {
      await api.readNotifications(selection);
      await getAdminUpdates();
    } catch (error) { reportNoticeError(error.message); }
  }

  const readAllAdminNotices = $('#read-all-admin-notices');
  readAllAdminNotices?.addEventListener('click', () => markAdminNotices({all:true}));

  let updatesRequest = 0;
  async function getAdminUpdates() {
    const request = ++updatesRequest;
    const update = await api.getUpdates();
    if (request === updatesRequest) renderNotifications(update);
    return update;
  }

  function renderNotifications({notifications, unread_count: unread}) {
    const badge = $('#admin-notice-count');
    badge.textContent = unread;
    badge.hidden = !unread;
    badge.closest('a').setAttribute('aria-label', 'Notifications, ' + unread + ' unread');
    if (!adminNotices) return;
    readAllAdminNotices.disabled = !unread;
    const {noticeItem, empty} = window.PrintoraActivity;
    const items = [...notifications].reverse();
    adminNotices.render(items, notice => markAdminNotices({ids:[notice.id]}));
    $('#notifications').replaceChildren(...(items.length
      ? items.slice(0,6).map(notice => noticeItem(notice,notice.read)) : [empty()]));
  }

  // Queue: the server owns the selected strategy and returns the sorted list.
  async function loadQueue() {
    const [queue, result] = await Promise.all([
      api.getQueue(filters().campus_id),
      api.listOrders(filters())
    ]);
    $('#strategy-select').value = queue.strategy;

    const printing = result.orders.filter(order => order.status === 'printing');
    const ready = result.orders.filter(order => order.status === 'ready');
    $('#queue-count').textContent = queue.orders.length;
    $('#printing-count').textContent = printing.length;
    $('#ready-count').textContent = ready.length;

    const pendingCount = $('#nav-pending');
    if (pendingCount) pendingCount.textContent = queue.orders.length;
    const details = new Map(result.orders.map(order => [order.id,order]));
    renderPendingOrders(queue.orders,details);
    for (const button of document.querySelectorAll('[data-strategy]')) {
      button.setAttribute('aria-pressed',String(button.dataset.strategy === queue.strategy));
    }
    $('#strategy-cards').setAttribute('aria-label','Active strategy: ' + titleCase(queue.strategy));
    renderProductionList('#printing-orders', printing, 'ready', 'Mark ready');
    renderProductionList('#ready-orders', ready, 'completed', 'Complete order');
  }

  function renderPendingOrders(orders,details) {
    const table = $('#queue-orders');
    if (!orders.length) return emptyRow(table, 10, 'The pending queue is clear.');

    const rows = orders.map((order,index) => {
      const row = document.createElement('tr');
      const detail = details.get(order.id);
      textCell(row,index+1);
      textCell(row,order.id,'mono');
      textCell(row,order.student_name);
      textCell(row,facultyName(detail?.faculty_id));
      addPrintJob(textCell(row, ''),order);
      textCell(row,(order.pages * order.copies) + ' printed pages');
      textCell(row, order.urgent ? 'Urgent' : 'Standard', order.urgent ? 'urgent-label' : '');
      textCell(row, formatMoney(order.total_piastres), 'amount');
      addStatus(textCell(row, ''), order.status);
      addActionButton(textCell(row, ''), order, 'printing', 'Start printing');
      return row;
    });
    table.replaceChildren(...rows);
  }

  function renderProductionList(selector, orders, nextStatus, buttonLabel) {
    const table = $(selector);
    if (!orders.length) return emptyRow(table, 5, 'No orders here right now.');

    const rows = orders.map(order => {
      const row = document.createElement('tr');
      textCell(row, order.id, 'mono');

      textCell(row, order.student_name);
      addPrintJob(textCell(row, ''), order);

      addStatus(textCell(row, ''), order.status);
      addActionButton(textCell(row, ''), order, nextStatus, buttonLabel, true);
      return row;
    });
    table.replaceChildren(...rows);
  }

  // History: filter in memory and show a detail dialog for the selected order.
  let allOrders = [];
  async function loadHistory() {
    const [result, stats] = await Promise.all([
      api.listOrders(filters()),
      api.getStats(filters())
    ]);
    allOrders = result.orders;
    renderHistory();

    const pendingCount = $('#nav-pending');
    if (pendingCount) pendingCount.textContent = stats.pending;
  }

  function renderHistory() {
    const search = $('#history-search').value.trim().toLowerCase();
    const status = $('#status-filter').value;
    const visibleOrders = allOrders.filter(order => {
      const hasStatus = status === 'all' || order.status === status;
      const hasSearchMatch = [order.id, order.student_name, order.title]
        .some(value => String(value).toLowerCase().includes(search));
      return hasStatus && hasSearchMatch;
    });

    $('#history-foot').textContent = visibleOrders.length
      ? `Showing ${visibleOrders.length} of ${allOrders.length} orders`
      : '';

    const table = $('#history-orders');
    if (!visibleOrders.length) return emptyRow(table, 7, 'No orders match these filters.');

    const rows = visibleOrders.map(order => {
      const row = document.createElement('tr');
      textCell(row, order.id, 'mono');
      textCell(row, order.student_name);
      textCell(row,campusName(order.campus_id));
      textCell(row,facultyName(order.faculty_id));
      addStatus(textCell(row, ''), order.status);
      textCell(row, formatMoney(order.total_piastres), 'amount');

      const detailsCell = textCell(row, '');
      const detailsButton = document.createElement('button');
      detailsButton.type = 'button';
      detailsButton.className = 'printora-button secondary detail-button';
      detailsButton.textContent = 'Details';
      detailsButton.dataset.detailId = order.id;
      detailsCell.append(detailsButton);
      return row;
    });
    table.replaceChildren(...rows);
  }

  function detailFields(list, fields) {
    for (const [label, value] of fields) {
      const row = document.createElement('div');
      const term = document.createElement('dt');
      const description = document.createElement('dd');
      term.textContent = label;
      description.append(value || '—');
      row.append(term, description);
      list.append(row);
    }
    return list;
  }

  function detailSection(title, fields, className = '') {
    const section = document.createElement('section');
    section.className = className;
    const heading = document.createElement('h3');
    heading.textContent = title;
    const fieldsList = document.createElement('dl');
    fieldsList.className = 'details-fields';
    section.append(heading, detailFields(fieldsList, fields));
    return section;
  }

  function formatDay(value) {
    const day = new Date(value);
    return value && !Number.isNaN(day.valueOf())
      ? day.toLocaleDateString('en-EG', {day:'2-digit', month:'short', year:'numeric'})
      : '—';
  }

  let detailedOrder;
  let orderTrigger;
  function showOrderDetails(order, trigger) {
    if (trigger) orderTrigger = trigger;
    detailedOrder = order;
    const status = document.createElement('span');
    addStatus(status, order.status);
    $('#order-detail').replaceChildren(
      detailSection('Order information', [
        ['Order ID', order.id], ['Order title', order.title], ['Order date', formatDate(order.created_at, true)],
        ['Status', status]
      ]),
      detailSection('Student information', [
        ['Student name', order.student_name], ['Student ID', order.student_id],
        ['Campus', campusName(order.campus_id)], ['Faculty', facultyName(order.faculty_id)]
      ]),
      detailSection('Printing information', [
        ['Print type', titleCase(order.type)], ['Pages', order.pages], ['Copies', order.copies],
        ['Total printed pages', order.pages * order.copies],
        ['Selected additional services', order.services?.length ? order.services.map(titleCase).join(', ') : 'None'],
        ['Urgency', order.urgent ? 'Urgent' : 'Standard']
      ]),
      detailSection('Order total', [['Total printing value', formatMoney(order.total_piastres)]], 'details-total')
    );
    const actions = $('#order-detail-actions');
    actions.replaceChildren();
    const next = {pending:'printing',printing:'ready',ready:'completed'}[order.status];
    if (next) addActionButton(actions, order, next, 'Mark as ' + titleCase(next));
    const dialog = $('#order-dialog');
    if (!dialog.open) {
      $('#order-detail').scrollTop = 0;
      dialog.showModal();
    }
  }

  // Shared actions
  async function updateOrder(button) {
    button.disabled = true;
    try {
      await api.updateStatus(button.dataset.id, button.dataset.action);
      showToast(`${button.dataset.id} updated`);
      await refreshPage();
      if ($('#order-dialog')?.open && detailedOrder?.id === button.dataset.id) {
        showOrderDetails({...detailedOrder, status:button.dataset.action});
        const nextAction = $('#order-detail-actions [data-action]') || $('#order-dialog .details-close');
        nextAction.focus();
        if (studentDialog?.open) {
          const row = Array.from($('#student-history').rows).find(item => item.cells[0].textContent === button.dataset.id);
          if (row) {
            row.cells[3].replaceChildren();
            addStatus(row.cells[3], button.dataset.action);
          }
        }
      }
    } catch (error) {
      showToast(error.message);
      button.disabled = false;
    }
  }

  async function refreshPage() {
    try {
      if (page === 'dashboard') await loadOverview();
      if (page === 'queue') await loadQueue();
      if (page === 'history') await loadHistory();
      setConnection(true);
    } catch (error) {
      setConnection(false);
      console.error(error);
    }
  }

  let lastRevision = null;
  async function checkForUpdates() {
    if (document.hidden) return;
    try {
      const update = await getAdminUpdates();
      if (lastRevision !== null && update.revision !== lastRevision) await refreshPage();
      lastRevision = update.revision;
    } catch {
      setConnection(false);
    }
  }

  document.addEventListener('click', event => {
    const actionButton = event.target.closest('[data-action]');
    if (actionButton && !actionButton.disabled) updateOrder(actionButton);

    const detailsButton = event.target.closest('[data-detail-id]');
    if (detailsButton) {
      const order = allOrders.find(item => item.id === detailsButton.dataset.detailId);
      if (order) showOrderDetails(order, detailsButton);
    }
  });

  $('#strategy-select')?.addEventListener('change', async event => {
    try {
      await api.setStrategy(event.target.value,filters().campus_id);
      await loadQueue();
    } catch (error) {
      showToast(error.message);
    }
  });
  $('#history-search')?.addEventListener('input', renderHistory);
  $('#status-filter')?.addEventListener('change', renderHistory);
  $('#order-dialog')?.addEventListener('click', event => {
    if (event.target === event.currentTarget) event.currentTarget.close();
  });
  $('#order-dialog')?.addEventListener('close', () => {
    const id = detailedOrder?.id;
    detailedOrder = undefined;
    const source = orderTrigger;
    orderTrigger = undefined;
    if (source?.isConnected) {
      source.focus();
    } else if (page === 'history') {
      const trigger = Array.from(document.querySelectorAll('[data-detail-id]')).find(button => button.dataset.detailId === id);
      (trigger || $('#history-search')).focus();
    }
  });


  const themeButton = $('#admin-theme');
  const systemTheme = matchMedia('(prefers-color-scheme: dark)');
  const themeKey = 'printora-theme';
  let preference;
  try { preference = localStorage.getItem(themeKey); } catch { /* Use the system theme. */ }
  function applyTheme() {
    const dark = preference === 'dark' || (preference !== 'light' && systemTheme.matches);
    document.documentElement.dataset.theme = dark ? 'dark' : 'light';
    themeButton.textContent = dark ? 'Light mode' : 'Dark mode';
    themeButton.setAttribute('aria-label', dark ? 'Switch to light theme' : 'Switch to dark theme');
  }
  themeButton.addEventListener('click', () => {
    preference = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark';
    try { localStorage.setItem(themeKey, preference); } catch { /* Keep the selection for this page. */ }
    applyTheme();
  });
  systemTheme.addEventListener('change', applyTheme);
  window.addEventListener('storage', event => {
    if (event.key !== themeKey) return;
    preference = event.newValue;
    applyTheme();
  });
  applyTheme();

  const campusSelect = $('#admin-campus');
  const facultySelect = $('#admin-faculty');
  let campusOptions = [];
  function filters() {
    return {campus_id:campusSelect.value, faculty_id:facultySelect?.value || ''};
  }

  function updateFaculties() {
    if (!facultySelect) return;
    const selected = campusOptions.filter(campus => !campusSelect.value || campus.id === campusSelect.value);
    facultySelect.replaceChildren(new Option('All faculties',''));
    for (const campus of selected) for (const faculty of campus.faculties)
      facultySelect.add(new Option(faculty.name,faculty.id));
  }

  const statusesForChart = {pending:'Pending',printing:'Printing',ready:'Ready',completed:'Completed'};
  const chartNS = 'http://www.w3.org/2000/svg';
  function chart(title,entries,format = String) {
    const panel = document.createElement('section');
    panel.className = 'printora-card chart-panel';
    const heading = document.createElement('h2');
    heading.textContent = title;
    panel.append(heading);
    if (!entries.some(([,value]) => value > 0)) {
      const empty = document.createElement('p');
      empty.textContent = 'No matching activity yet.';
      panel.append(empty);
      return panel;
    }
    const max = Math.max(...entries.map(([,value]) => value));
    for (const [label,value] of entries) {
      const row = document.createElement('div');
      row.className = 'chart-line';
      const name = document.createElement('span');
      const amount = document.createElement('strong');
      name.textContent = label; amount.textContent = format(value);
      const svg = document.createElementNS(chartNS,'svg');
      svg.setAttribute('viewBox','0 0 100 10');
      svg.setAttribute('preserveAspectRatio','none');
      svg.setAttribute('aria-hidden','true');
      const bar = document.createElementNS(chartNS,'rect');
      bar.setAttribute('width',String(value/max*100)); bar.setAttribute('height','10');
      svg.append(bar); row.append(name,svg,amount); panel.append(row);
    }
    return panel;
  }

  function statusChart(stats) {
    const entries = Object.entries(statusesForChart).map(([key,label]) => [label,stats[key]]);
    const total = entries.reduce((sum,[,value]) => sum + value,0);
    if (!total) return chart('Order status',entries);
    const panel = document.createElement('section');
    panel.className = 'printora-card chart-panel';
    const heading = document.createElement('h2');
    heading.textContent = 'Order status';
    const layout = document.createElement('div');
    layout.className = 'status-chart';
    const svg = document.createElementNS(chartNS,'svg');
    svg.setAttribute('viewBox','0 0 100 100');
    svg.setAttribute('aria-hidden','true');
    const labels = document.createElement('ul');
    let offset = 0;
    entries.forEach(([label,value],index) => {
      const color = 'var(--chart-status-' + index + ')';
      const share = value / total;
      if (share > 0) {
        const segment = document.createElementNS(chartNS,'circle');
        for (const [key,data] of Object.entries({cx:50,cy:50,r:39,pathLength:1,fill:'none',stroke:color,
          'stroke-width':14,'stroke-dasharray':share + ' ' + (1-share),'stroke-dashoffset':-offset,transform:'rotate(-90 50 50)'}))
          segment.setAttribute(key,String(data));
        svg.append(segment);
      }
      offset += share;
      const entry = document.createElement('li');
      const dot = document.createElement('span');
      dot.style.backgroundColor = color;
      entry.append(dot,label + ': ' + value);
      labels.append(entry);
    });
    layout.append(svg,labels);
    panel.append(heading,layout);
    return panel;
  }

  function campusName(id) { return campusOptions.find(campus => campus.id === id)?.name || '—'; }
  function facultyName(id) {
    return campusOptions.flatMap(campus => campus.faculties).find(faculty => faculty.id === id)?.name || '—';
  }
  function showAdminView() {
    if (page !== 'dashboard') return;
    const routes = {students:'Students',analytics:'Campus analytics',activity:'Notifications','admin-profile':'Admin Profile',patterns:'Patterns Monitor'};
    const hash = location.hash.slice(1);
    const active = Object.hasOwn(routes,hash) ? hash : '';
    document.querySelector('.topbar h1').textContent = routes[active] || 'Overview';
    for (const section of document.querySelectorAll('.admin-overview')) section.hidden = Boolean(active);
    for (const section of document.querySelectorAll('.admin-view')) section.hidden = section.id !== active;
    document.querySelector('.page-content > .filter-bar').hidden = ['activity','admin-profile','patterns'].includes(active);
    for (const link of document.querySelectorAll('.sidebar nav a')) {
      const selected = active ? link.hash === '#' + active : link.getAttribute('href') === 'index.html';
      link.classList.toggle('active', selected);
      if (selected) link.setAttribute('aria-current','page');
      else link.removeAttribute('aria-current');
    }
  }
  window.addEventListener('hashchange',showAdminView);
  showAdminView();
  document.querySelectorAll('[data-strategy]').forEach(button => button.addEventListener('click',() => {
    const select = $('#strategy-select');
    select.value = button.dataset.strategy;
    select.dispatchEvent(new Event('change'));
  }));

  let selectedStudent;
  const studentDialog = $('#student-drawer');

  function addAccountStatus(cell, active) {
    addStatus(cell, active ? 'active' : 'inactive');
  }

  function showStudentDetails(user, orders) {
    selectedStudent = user;
    const nameParts = user.full_name.trim().split(/\s+/);
    const initials = [nameParts[0], nameParts.length > 1 ? nameParts.at(-1) : '']
      .map(part => Array.from(part)[0] || '').join('').toUpperCase();
    $('#student-avatar').textContent = initials;
    $('#student-name').textContent = user.full_name;
    const status = $('#student-account-badge');
    status.replaceChildren();
    addAccountStatus(status, user.active);
    const information = $('#student-information');
    information.replaceChildren();
    detailFields(information, [
      ['Full name', user.full_name], ['Student ID', user.student_id], ['Campus', user.campus],
      ['Faculty', user.faculty], ['Email', user.email], ['Username', user.username],
      ['Registration date', formatDay(user.created_at)], ['Last order date', formatDay(user.last_order_at)]
    ]);
    const history = $('#student-history');
    history.replaceChildren();
    if (!orders.length) emptyRow(history, 6, 'No printing requests yet.');
    for (const order of orders) {
      const row = history.insertRow();
      textCell(row, order.id, 'mono');
      textCell(row, order.title);
      textCell(row, formatDay(order.created_at), 'date-cell');
      addStatus(textCell(row, ''), order.status);
      textCell(row, formatMoney(order.total_piastres), 'amount');
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'printora-button secondary detail-button';
      button.textContent = 'Details';
      button.setAttribute('aria-label', 'Details for order ' + order.id);
      button.addEventListener('click', async () => {
        if (button.dataset.loading) return;
        button.dataset.loading = 'true';
        try {
          const {orders} = await api.listOrders({search:order.id});
          if (!studentDialog.open || selectedStudent !== user) return;
          const fullOrder = orders.find(item => item.id === order.id);
          if (!fullOrder) throw new Error('Order not found.');
          showOrderDetails(fullOrder, button);
        } catch (error) { showToast(error.message); }
        finally { delete button.dataset.loading; }
      });
      row.insertCell().append(button);
    }
    const action = $('#student-account-action');
    action.textContent = user.active ? 'Disable Account' : 'Reactivate Account';
    action.disabled = false;
    if (!studentDialog.open) {
      $('.details-body', studentDialog).scrollTop = 0;
      studentDialog.showModal();
    }
  }

  $('#student-account-action')?.addEventListener('click', async event => {
    const user = selectedStudent;
    if (!user || (user.active && !confirm('Disable this student account and sign them out?'))) return;
    const button = event.currentTarget;
    button.disabled = true;
    try {
      await api.studentStatus(user.student_id, !user.active);
      user.active = !user.active;
      if (studentDialog.open && selectedStudent === user) {
        const status = $('#student-account-badge');
        status.replaceChildren();
        addAccountStatus(status, user.active);
        button.textContent = user.active ? 'Disable Account' : 'Reactivate Account';
      }
      await loadCampusDetails();
    } catch (error) { showToast(error.message); }
    finally {
      if (selectedStudent === user) button.disabled = false;
    }
  });

  studentDialog?.addEventListener('close', () => {
    const id = selectedStudent?.student_id;
    selectedStudent = undefined;
    if ($('#students').hidden) return;
    const trigger = Array.from(document.querySelectorAll('[data-student-details]'))
      .find(button => button.dataset.studentDetails === id);
    (trigger || $('#student-search')).focus();
  });

  async function loadCampusDetails() {
    const table = $('#registered-students');
    if (!table) return;
    const selection = filters();
    const search = $('#student-search').value;
    try {
      const [{students},{campuses}] = await Promise.all([
        api.listStudents({...selection,search}),api.analytics(selection)
      ]);
      if (selection.campus_id !== campusSelect.value || selection.faculty_id !== facultySelect.value ||
          search !== $('#student-search').value) return;
      table.replaceChildren();
      const visible = students.filter(user => user.role === 'student' &&
        campusOptions.some(c => c.id === user.campus_id && c.faculties.some(f => f.id === user.faculty_id)));
      for (const user of visible) {
        const row = table.insertRow();
        for (const value of [user.full_name,user.student_id,user.campus,user.faculty,
          formatDay(user.last_order_at),user.order_count]) row.insertCell().textContent = value;
        row.cells[4].className = 'date-cell';
        addAccountStatus(row.insertCell(), user.active);
        const details = document.createElement('button');
        details.type = 'button';
        details.className = 'printora-button secondary detail-button';
        details.textContent = 'Details';
        details.dataset.studentDetails = user.student_id;
        details.setAttribute('aria-label', 'Details for ' + user.full_name);
        details.addEventListener('click',async () => {
          if (details.dataset.loading) return;
          details.dataset.loading = 'true';
          try {
            const {orders} = await api.studentOrders(user.student_id);
            if (details.isConnected && !$('#students').hidden) showStudentDetails(user, orders);
          } catch (error) { showToast(error.message); }
          finally { delete details.dataset.loading; }
        });
        row.insertCell().append(details);
      }
      $('#students-feedback').textContent = visible.length ? '' : 'No matching students.';
      const analytics = $('#campus-analytics');
      $('#stat-students').textContent = campuses.reduce((total,campus) => total+campus.registered_students,0);
      analytics.replaceChildren(
        chart('Registered students',campuses.map(c => [c.campus,c.registered_students])),
        chart('Orders by campus',campuses.map(c => [c.campus,c.total_orders])),
        chart('Completed printing value',campuses.map(c => [c.campus,c.completed_value_piastres]),formatMoney)
      );
      const totals = key => {
        const merged = new Map();
        for (const c of campuses) for(const [label,count] of Object.entries(c[key])) merged.set(label,(merged.get(label)||0)+count);
        return [...merged].sort((a,b) => b[1]-a[1]);
      };
      analytics.append(chart('Orders by faculty',totals('orders_per_faculty').map(([k,v]) => [facultyName(k),v])),
        chart('Print types',totals('print_types').map(([k,v]) => [titleCase(k),v])),
        chart('Additional services',totals('services').map(([k,v]) => [titleCase(k.replaceAll('_',' ')),v])));
      const stats = await api.getStats(selection);
      analytics.append(statusChart(stats));
    } catch (error) { $('#students-feedback').textContent = error.message; }
  }

  async function refreshFilters() {
    await Promise.all([refreshPage(),loadCampusDetails()]);
  }

  campusSelect.addEventListener('change',() => { updateFaculties(); refreshFilters(); });
  facultySelect?.addEventListener('change',refreshFilters);
  $('#student-search')?.addEventListener('input',loadCampusDetails);
  fetch('/api/campuses').then(async response => {
    if (!response.ok) throw new Error('Could not load campuses.');
    campusOptions = (await response.json()).campuses;
    if (page !== 'queue') campusSelect.add(new Option('All campuses',''));
    for (const campus of campusOptions) campusSelect.add(new Option(campus.name,campus.id));
    updateFaculties();
    return refreshFilters();
  }).then(checkForUpdates).catch(error => showToast(error.message));
  const updateTimer = setInterval(checkForUpdates, 2500);
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) {
      refreshPage();
      checkForUpdates();
    }
  });
  window.addEventListener('pagehide', () => clearInterval(updateTimer), { once: true });
})();
