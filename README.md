# Printora

Printora is a campus-printing course project for Egyptian Chinese University. A single Crow server provides a Student Portal and an Admin Portal. The student portal supports campus-specific signup, live quotes, customizable orders, receipts, tracking, and notifications. The admin portal provides campus and faculty filters, queue scheduling, order management, student account controls, analytics, notifications, and a Patterns Monitor.

## Technology and requirements

- C++17, Crow, standalone Asio, and SQLite
- HTML, CSS, vanilla JavaScript, and locally rendered SVG charts
- Windows x64, Visual Studio 2022 with the Desktop development with C++ workload, and a Windows SDK with `winsqlite3`
- CMake and Ninja from Visual Studio 2022, and PowerShell
- A modern browser. Node.js is optional for JavaScript syntax checks.

The source includes Crow and Asio headers and their licenses under `third_party/`. The Windows build uses the SDK SQLite library by default. An optional local SQLite amalgamation can be supplied with `PRINTORA_SQLITE_DIR`. No service or dependency downloads occur during the standard build.

## Build and launch

Run these commands from the repository root in a Windows PowerShell terminal.

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\build-release.ps1
.\build\release\printora_server.exe --provision-admin
.\build\release\printora_server.exe
```

Run administrator provisioning in an interactive terminal while the server is stopped. Choose a new 15–128 character password and confirm it at the hidden prompts. The reserved local sign-in email is `admin@printora.test`. An existing administrator retains their password.

Open `http://localhost:8080/`. Students choose **Create a student account**, select their campus and a faculty offered there, and enter their student ID, username, email, and password. After signup, sign in with the registered email. Use the `localhost` hostname consistently.

The application initializes a fresh database automatically at `database/printora.db` on provisioning or first launch. The SQL sources create orders, accounts, sessions, campus data, strategies, student notifications, and Patterns Monitor storage. [Database migrations](docs/DATABASE_MIGRATIONS.md) describes the version 3 upgrade and backup procedure. The admin notification observer initializes its own table. The executable accepts optional database-path and port arguments, and provisioning accepts an optional database path. Use the same path for provisioning and serving a separate installation.

## Design patterns

- **Factory Method** — `PrintCreator` defines the product creation interface. Concrete creators build documents, presentations, and posters.
- **Decorator** — `PrintDecorator` wraps a `PrintProduct`. Color printing, binding, and lamination add costs and descriptions.
- **Singleton** — `PrintQueueManager::getInstance()` provides the process-wide order service.
- **Strategy** — `QueueContext` delegates sorting to FIFO, shortest job first, or urgent first. Each campus saves its own strategy.
- **Observer** — `OrderEventPublisher` delivers committed order changes to dashboard, admin notification, and student notification observers.

See [FINAL_TECHNICAL_VERIFICATION.md](docs/FINAL_TECHNICAL_VERIFICATION.md) for participants, interfaces, and audit evidence.

## Tests

```powershell
$ctest = Get-ChildItem -Path "$env:ProgramFiles\Microsoft Visual Studio\2022\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe" |
    Select-Object -First 1 -ExpandProperty FullName
& $ctest --test-dir build/release --output-on-failure
```

The 11 CTest targets include unit, repository, and HTTP integration checks. Database tests use temporary SQLite databases.

## Layout

| Path | Contents |
|---|---|
| `backend/` | Crow entry point, order service, pricing, patterns, authentication, campus services, persistence, and tests |
| `backend/patterns/` | Factory Method, Decorator, Singleton, Strategy, and reusable Observer code |
| `docs/` | Technical verification and UML reference |
| `frontend/` | Authentication, Student Portal, Admin Portal, and shared design assets |
| `database/*.sql` | Base SQLite schema, account migration, and campus migration |
| `scripts/` | Reproducible MSVC x64 Release build |
| `third_party/` | Crow and standalone Asio headers and licenses |

## Known limitations

- This is a loopback-only Windows classroom demo using HTTP. Cookies are HttpOnly and SameSite=Strict. Network deployment requires HTTPS and Secure cookies, plus a dedicated production deployment review.
- Patterns Monitor stores five cumulative counters and the latest 200 real events in the selected SQLite database. Counters and event timestamps persist across restarts. The admin notification feed is separate and limited to the latest 20.
- The app records print requests and estimates. It does not upload documents, process payment, or control a physical printer.
- Campus and faculty options come from the seeded migration data. Pre-account orders are excluded from the order interface and remain in the database until separately reviewed.

