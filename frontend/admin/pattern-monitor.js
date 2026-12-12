(() => {
  const page = document.querySelector('#patterns');
  const filter = page.querySelector('#pattern-filter');
  const search = page.querySelector('#pattern-search');
  const refresh = page.querySelector('#pattern-refresh');
  const pause = page.querySelector('#pattern-pause');
  const counts = page.querySelector('#pattern-counts');
  const history = page.querySelector('#pattern-events');
  const feedback = page.querySelector('#pattern-status');
  const patterns = ['Factory Method', 'Decorator', 'Singleton', 'Strategy', 'Observer'];
  const clock = new Intl.DateTimeFormat(undefined, {dateStyle: 'short', timeStyle: 'medium'});
  const strategies = {fifo: 'FIFO', sjf: 'Shortest Job First', urgent_first: 'Urgent First'};
  const values = new Map();
  let events = [];
  let loaded = false;
  let paused = false;
  let timer;
  let request;

  for (const name of patterns) {
    filter.add(new Option(name, name));
    const card = document.createElement('article');
    card.className = 'metric';
    const label = document.createElement('span');
    label.textContent = name;
    const value = document.createElement('strong');
    value.textContent = '—';
    values.set(name, value);
    card.append(label, value);
    counts.append(card);
  }

  function render() {
    const query = search.value.trim().toLowerCase();
    const rows = [];
    for (const event of events) {
      const detail = [event.description, event.campus_id, event.order_id].filter(Boolean);
      if (event.strategy) {
        const current = strategies[event.strategy] || event.strategy;
        const previous = strategies[event.previous_strategy] || event.previous_strategy;
        detail.push(previous ? previous + ' → ' + current : current);
      }
      if (event.pending_count !== undefined) detail.push('Pending orders: ' + event.pending_count);
      const fields = [event.pattern, event.class_name, event.operation, detail.join(' · ')];
      if (query && !fields.some(value => value.toLowerCase().includes(query))) continue;
      const row = document.createElement('tr');
      const time = document.createElement('time');
      const date = new Date(event.timestamp);
      if (Number.isFinite(date.getTime())) {
        time.dateTime = event.timestamp;
        time.textContent = clock.format(date);
      }
      for (const value of [time, ...fields]) row.insertCell().append(value);
      rows.push(row);
    }
    if (loaded && !rows.length) {
      const row = document.createElement('tr');
      const cell = row.insertCell();
      cell.className = 'state-cell';
      cell.colSpan = 5;
      cell.textContent = query || filter.value ? 'No matching execution events.' : 'No execution events this session.';
      rows.push(row);
    }
    history.replaceChildren(...rows);
  }

  function schedule() {
    clearTimeout(timer);
    if (!paused && !page.hidden && !document.hidden) timer = setTimeout(load, 3000);
  }

  async function load() {
    clearTimeout(timer);
    request?.abort();
    const controller = new AbortController();
    request = controller;
    if (!loaded) feedback.textContent = 'Loading execution events…';
    try {
      const data = await window.PrintoraAdminAPI.patternEvents(filter.value, controller.signal);
      if (controller.signal.aborted) return;
      loaded = true;
      events = data.events;
      for (const [name, value] of values) value.textContent = data.counters[name].toLocaleString();
      if (feedback.textContent) feedback.textContent = '';
      render();
    } catch (error) {
      if (!controller.signal.aborted) feedback.textContent = error.message;
    } finally {
      if (request === controller) {
        request = undefined;
        schedule();
      }
    }
  }

  function updateVisibility() {
    clearTimeout(timer);
    if (page.hidden || document.hidden) request?.abort();
    else if (!paused || !loaded) load();
  }

  filter.addEventListener('change', () => {
    loaded = false;
    events = [];
    render();
    load();
  });
  search.addEventListener('input', render);
  refresh.addEventListener('click', load);
  pause.addEventListener('click', () => {
    paused = !paused;
    pause.textContent = paused ? 'Resume live updates' : 'Pause live updates';
    if (paused) {
      clearTimeout(timer);
      request?.abort();
    } else load();
  });
  window.addEventListener('hashchange', updateVisibility);
  document.addEventListener('visibilitychange', updateVisibility);
  window.addEventListener('pagehide', () => {
    clearTimeout(timer);
    request?.abort();
  });
  updateVisibility();
})();
