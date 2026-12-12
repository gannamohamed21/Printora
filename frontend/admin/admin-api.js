(() => {
  const BASE_URL = '/api/admin';
  async function request(path, options = {}) {

    const response = await fetch(`${BASE_URL}${path}`, {
      ...options,
      headers: { 'Content-Type': 'application/json', 'X-Printora-Request': '1', ...(options.headers || {}) }
    });
    const data = await response.json().catch(() => ({}));
    if (response.status === 401) location.replace("/");
    if (!response.ok) throw new Error(data.error || `Request failed (${response.status})`);
    return data;
  }

  window.PrintoraAdminAPI = {
    clearNotifications: selection => request('/notifications/clear', {method:'POST', body:JSON.stringify(selection)}),
    readNotifications: selection => request('/notifications/read', {method:'POST', body:JSON.stringify(selection)}),
    patternEvents: (pattern, signal) => request('/pattern-events' + (pattern ? '?' + new URLSearchParams({pattern}) : ''), {signal}),
    listStudents: filters => request("/students?" + new URLSearchParams(filters)),
    analytics: filters => request("/analytics?" + new URLSearchParams(filters)),
    studentOrders: id => request("/students/" + encodeURIComponent(id) + "/orders"),
    studentStatus: (id,active) => request("/students/" + encodeURIComponent(id) + "/status",{method:"PATCH",body:JSON.stringify({active})}),
    listOrders: filters => request('/orders?' + new URLSearchParams(filters)),
    getQueue: campus => request('/queue?' + new URLSearchParams({ campus_id: campus })),
    setStrategy: (strategy,campus_id) => request('/strategy', {
      method: 'PUT', body: JSON.stringify({ strategy,campus_id })
    }),
    updateStatus: (id, status) => request(`/orders/${encodeURIComponent(id)}/status`, {
      method: 'PATCH', body: JSON.stringify({ status })
    }),
    getStats: filters => request('/stats?' + new URLSearchParams(filters)),
    getUpdates: () => request('/updates')
  };
})();
