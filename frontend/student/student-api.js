async function request(path, expectedStatus, { data, signal } = {}) {
  let response;
  try {
    response = await fetch(path, {
      method: data ? "POST" : "GET",
      headers: data ? { "Content-Type": "application/json", "X-Printora-Request": "1" } : undefined,
      body: data ? JSON.stringify(data) : undefined,
      cache: "no-store",
      signal,
    });
  } catch (error) {
    if (signal?.aborted) throw error;
    const networkError = new Error("Printora is unreachable. Check your connection and try again.");
    networkError.network = true;
    throw networkError;
  }

  const result = await response.json().catch(() => null);
  if (response.status !== expectedStatus || !result) {
    if (response.status === 401) location.replace("/");
    const error = new Error(result?.error || "Printora returned an unexpected response. Try again shortly.");
    error.status = response.status;
    throw error;
  }
  return result;
}

export function quoteOrder(data, signal) {
  return request("/api/orders/quote", 200, { data, signal });
}

export function createOrder(data) {
  return request("/api/orders", 201, { data });
}

export function getOrder(id, signal) {
  return request(`/api/orders/${encodeURIComponent(id)}`, 200, { signal });
}

export function listMyOrders(signal) {
  return request("/api/student/orders", 200, { signal });
}
