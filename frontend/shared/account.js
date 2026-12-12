(() => {
  const account = document.querySelector("#portal-account");
  if (!account) return;
  const profile = account.querySelector("[data-account-profile]");
  const button = account.querySelector("button");
  const feedback = account.querySelector("[role=status]");
  const initials = account.querySelector("[data-account-initials]");
  const profileLink = account.querySelector("[data-account-link]");
  const menuButton = document.querySelector(".shell-menu");
  const navigation = document.querySelector(".sidebar nav");
  account.querySelector("summary").setAttribute("aria-label", "Account menu");
  function closeNavigation() {
    document.body.classList.remove("drawer-open");
    menuButton?.setAttribute("aria-expanded","false");
    menuButton?.setAttribute("aria-label","Open navigation");
  }
  menuButton?.addEventListener("click",() => {
    const open = document.body.classList.toggle("drawer-open");
    menuButton.setAttribute("aria-expanded",String(open));
    menuButton.setAttribute("aria-label",open ? "Close navigation" : "Open navigation");
    if (open) (navigation?.querySelector("[aria-current=page]") || navigation?.querySelector("a"))?.focus();
  });
  navigation?.addEventListener("click",event => {
    if (event.target.closest("a") && document.body.classList.contains("drawer-open")) {
      closeNavigation();
      menuButton.focus();
    }
  });
  document.addEventListener("keydown",event => {
    if (event.key !== "Escape") return;
    if (document.body.classList.contains("drawer-open")) { closeNavigation(); menuButton.focus(); }
    const details = account.querySelector("details");
    if (details?.open) { details.open = false; details.querySelector("summary").focus(); }
  });
  async function refreshProfile() {
    try {
      const response = await fetch("/api/auth/me", { cache: "no-store" });
      if (response.status === 401) { location.replace("/"); return; }
      if (!response.ok) throw new Error();
      const user = await response.json();
      profile.textContent = user.full_name;
      const letters = user.full_name.trim().split(/\s+/).slice(0,2).map(part => [...part][0]).join("").toUpperCase();
      if (initials) initials.textContent = letters;
      if (profileLink) {
        profileLink.textContent = user.role === "admin" ? "Admin Profile" : "My Profile";
        profileLink.href = user.role === "admin" ? "/admin/#admin-profile" : "/student/#profile";
        profileLink.onclick = () => { profileLink.closest("details").open = false; };
      }
      const profileAvatar = document.querySelector("#profile-avatar");
      if (profileAvatar) profileAvatar.textContent = letters;
      const receiptIdentity = document.querySelector("#receipt-identity");
      if (receiptIdentity) receiptIdentity.textContent = [user.student_id,user.campus,user.faculty].filter(Boolean).join(" · ");
      const adminProfile = document.querySelector("#admin-profile-data");
      if (adminProfile) {
        const avatar = document.querySelector("#admin-profile-avatar");
        if (avatar) avatar.textContent = letters;
        const name = document.querySelector("#admin-profile-name");
        if (name) name.textContent = user.full_name;
        const fields = [["Full name",user.full_name],["Email",user.email],["Username",user.username],
          ["Role","Administrator"],["Account type","Local Printora account"]];
        adminProfile.replaceChildren(...fields.map(([label,value]) => {
          const row = document.createElement("div");
          const term = document.createElement("dt");
          const description = document.createElement("dd");
          term.textContent = label;
          description.textContent = value;
          row.append(term,description);
          return row;
        }));
      }
      const campus = document.querySelector("#printing-campus");
      if (campus) campus.textContent = user.campus;
      const tracking = document.querySelector("#tracking-campus");
      if (tracking) tracking.textContent = user.campus;
    } catch {
      feedback.textContent = "Could not load your profile.";
    }
  }
  button.addEventListener("click", async () => {
    button.disabled = true;
    try {
      const response = await fetch("/api/auth/logout", { method: "POST", headers: { "X-Printora-Request": "1" } });
      if (!response.ok && response.status !== 401) throw new Error();
      location.replace("/");
    } catch {
      button.disabled = false;
      feedback.textContent = "Could not sign out. Try again.";
    }
  });
  window.addEventListener("pageshow", refreshProfile);
})();
