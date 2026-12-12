const login = document.querySelector("#login");
const signup = document.querySelector("#signup");
const feedback = document.querySelector("#auth-feedback");
const campus = signup.elements.campus_id;
const faculty = signup.elements.faculty_id;
const signupButton = document.querySelector("#signup-next");
const backButton = document.querySelector("#signup-back");
const steps = [...signup.querySelectorAll("[data-step]")];
let step = 0;
let submitting = false;
let campuses = [];
let savedTheme;
try { savedTheme = localStorage.getItem("printora-theme"); } catch { /* Use the system preference. */ }
document.documentElement.dataset.theme = savedTheme ||
  (matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");

function portal(role) {
  location.replace(role === "admin" ? "/admin/" : "/student/");
}

async function submit(path, data) {
  const response = await fetch(path, {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-Printora-Request": "1" },
    body: JSON.stringify(data),
  });
  const result = await response.json();
  if (!response.ok) throw new Error(result.error || "The request could not be completed.");
  return result;
}

function showSignup(show) {
  document.querySelector("#sign-in").hidden = show;
  document.querySelector("#sign-up").hidden = !show;
}

function showStep(next) {
  step = next;
  steps.forEach((section, index) => { section.hidden = index !== step; });
  document.querySelectorAll(".signup-progress li").forEach((item,index) => {
    if (index === step) item.setAttribute("aria-current","step");
    else item.removeAttribute("aria-current");
  });
  backButton.hidden = step === 0;
  signupButton.textContent = step === 2 ? "Create account" : "Continue";
}
backButton.addEventListener("click", () => { feedback.textContent = ""; showStep(step - 1); });
showStep(0);

campus.addEventListener("change", () => {
  const selected = campuses.find(item => item.id === campus.value);
  faculty.replaceChildren(new Option("Choose a faculty", ""));
  for (const item of selected?.faculties || []) faculty.add(new Option(item.name, item.id));
  faculty.disabled = !selected;
});

async function loadCampuses() {
  try {
    const response = await fetch("/api/campuses");
    if (!response.ok) throw new Error();
    campuses = (await response.json()).campuses;
    campus.replaceChildren(new Option("Choose a campus", ""));
    for (const item of campuses) campus.add(new Option(item.name, item.id));
    campus.disabled = false;
    signupButton.disabled = false;
  } catch {
    feedback.textContent = "Could not load campuses. Refresh to try again.";
  }
}

document.querySelector("#show-password").addEventListener("change", event => {
  document.querySelector("#login-password").type = event.target.checked ? "text" : "password";
});

document.querySelector("#show-signup-passwords").addEventListener("change",event => {
  for (const field of [signup.elements.password,signup.elements.confirm_password])
    field.type = event.target.checked ? "text" : "password";
});
signup.addEventListener("input",event => {
  if (!["password","confirm_password"].includes(event.target.name)) return;
  const confirmation = signup.elements.confirm_password.value;
  document.querySelector("#confirmation-feedback").textContent = !confirmation ? "" :
    confirmation === signup.elements.password.value ? "Passwords match." : "Passwords do not match.";
});

for (const form of [login, signup]) {
  form.addEventListener("submit", async event => {
    event.preventDefault();
    if (submitting) return;
    if (form === signup) {
      for (const field of steps[step].querySelectorAll("select,input")) {
        if (!field.reportValidity()) return;
      }
      if (step < 2) { feedback.textContent = ""; showStep(step + 1); return; }
    }
    const button = form === signup ? signupButton : form.querySelector("button");
    const data = Object.fromEntries(new FormData(form));
    submitting = true;
    button.disabled = true;
    feedback.textContent = form === signup ? "Creating account…" : "Signing in…";
    try {
      if (form === signup) {
        if ([...data.password].length < 15 || [...data.password].length > 128) throw new Error("Use 15 to 128 password characters.");
        if (data.password !== data.confirm_password) throw new Error("Passwords do not match.");
        await submit("/api/auth/signup", data);
        const user = await submit("/api/auth/login", { email:data.email,password:data.password });
        form.reset();
        portal(user.role);
      } else {
        const user = await submit("/api/auth/login", data);
        form.reset();
        portal(user.role);
      }
    } catch (error) {
      feedback.textContent = error.message || "Could not reach Printora.";
      if (form === signup) {
        if (/campus|faculty/i.test(error.message)) showStep(0);
        else if (/full name|student ID|email/i.test(error.message)) showStep(1);
      }
    } finally {
      submitting = false;
      button.disabled = false;
    }
  });
}

if (new URLSearchParams(location.search).get("signup") === "1") {
  showSignup(true);
  loadCampuses();
}
fetch("/api/auth/me", { cache: "no-store", signal: AbortSignal.timeout(1500) }).then(async response => {
  if (response.ok) { portal((await response.json()).role); return; }
  playOpening();
}).catch(playOpening);

function playOpening() {
  if (location.search || matchMedia("(prefers-reduced-motion: reduce)").matches) return;
  try {
    if (sessionStorage.getItem("printora-opening")) return;
    sessionStorage.setItem("printora-opening","1");
  } catch { return; }
  const opening = document.querySelector("#opening");
  opening.hidden = false;
  window.setTimeout(() => { opening.hidden = true; }, 2550);
}
