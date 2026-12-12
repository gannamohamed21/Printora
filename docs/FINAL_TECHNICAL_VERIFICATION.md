# Printora final technical verification

**Scope:** Windows x64 university submission. Audit date: 12 December 2026, Cairo. The repository-equivalent copy was built and exercised independently. An academic report was not supplied for line-by-line comparison.

## Architecture and UML reference

A single Crow application in `backend/main.cpp` registers authentication, student, campus, admin, and static routes. Student routes work through `PrintQueueManager`; admin order routes accept `IOrderService&`. Campus services store campus configuration and filter orders. The browser uses two authenticated portals with shared theme, account, and notification components. Monetary amounts are integer piastres.

| Pattern | UML participants and relationships | Main method and application interaction |
|---|---|---|
| Factory Method | Abstract creator `PrintCreator`; concrete creators `DocumentCreator`, `PresentationCreator`, `PosterCreator`. Abstract product `PrintProduct`; concrete products `DocumentProduct`, `PresentationProduct`, `PosterProduct`. Concrete creators and products inherit their respective bases. Products store `pageCount`. | `virtual std::unique_ptr<PrintProduct> createProduct(int pages, int copies) = 0`. The pricing service selects a creator by order type and invokes its virtual method. Each implementation constructs its corresponding product. |
| Decorator | `PrintDecorator : public PrintProduct` has an owned `std::unique_ptr<PrintProduct> product`. `ColorPrintingDecorator`, `BindingDecorator`, and `LaminationDecorator` inherit it. Color and lamination store `pageCount`; binding stores `copyCount`. | `std::int64_t cost() const` and `std::string description() const` are virtual product operations. `PricingService::quote(OrderType, int, int, const std::vector<PrintService>&) const` wraps the product once per selected service, then evaluates the chain. |
| Singleton | `PrintQueueManager : public IOrderService` has a private constructor and destructor and deleted copy operations. It owns `std::unique_ptr<OrderRepository> repository` and borrows `IOrderEvents* events`. | `static PrintQueueManager& getInstance()` returns a function-local static. `void initialize(const std::string&, IOrderEvents&)` configures it at startup. `listOrders() const` and `StatusResult updateStatus(const std::string&, OrderStatus)` implement the shared contract. `createOrder` quotes, saves, then publishes. |
| Strategy | Abstract `QueueStrategy`; `FIFOStrategy`, `SJFStrategy`, and `UrgentFirstStrategy` implement it. `QueueContext` owns `std::unique_ptr<QueueStrategy> strategy_` and synchronizes access with `mutex_`. | `virtual void sort(std::vector<Order>&) const = 0`; `void setStrategy(std::unique_ptr<QueueStrategy>)`; `std::vector<Order> schedule(std::vector<Order>) const`. `CampusService::queue` obtains the campus pending orders and delegates to the selected strategy. SJF uses pages × copies; urgent-first groups urgent orders first. Ties use creation time and numeric order ID ordering. |
| Observer | `OrderEventPublisher : public IOrderEvents` holds non-owning `IOrderObserver*` entries. `DashboardObserver`, `NotificationObserver`, and `StudentNotificationObserver` implement `IOrderObserver`. `AdminModule` owns the subject and the first two observers. The server keeps the student observer alive during request handling. | `void attach(IOrderObserver&)`, `void detach(IOrderObserver&)`, `void publish(const OrderEvent&)`, and `virtual void update(const OrderEvent&) = 0`. After a successful write, the order manager publishes `Created` or `StatusChanged`. Observers update dashboard revision and persist admin/student notifications independently. Observer exceptions are isolated. |

Relevant sources:

- Factory and product declarations and implementations: `backend/patterns/factory/PrintCreator.{hpp,cpp}` and `PrintProduct.{hpp,cpp}`.
- Decorators and their client: `backend/patterns/decorator/PrintDecorator.{hpp,cpp}` and `backend/student/pricing/PricingService.{hpp,cpp}`.
- Order service and shared contracts: `backend/patterns/singleton/PrintQueueManager.{hpp,cpp}`, `backend/shared/IOrderService.hpp`, `backend/shared/Order.hpp`, and `backend/shared/OrderEvent.hpp`.
- Strategies and campus integration: `backend/patterns/strategy/QueueStrategy.{hpp,cpp}` and `backend/campus/CampusService.{hpp,cpp}`.
- Observer wiring: `backend/patterns/observer/{IOrderObserver.hpp,OrderEventPublisher.hpp,OrderEventPublisher.cpp}`, `backend/admin/AdminObservers.{hpp,cpp}`, `backend/admin/AdminModule.{hpp,cpp}`, and `backend/campus/CampusService.{hpp,cpp}`.

The abstractions have operational roles in the application. Product wrappers use exclusive ownership; polymorphic bases have virtual destructors. The order service receives an event interface rather than depending on browser notifications. The order manager remains a single process-wide service and is initialized before serving requests. The synchronous demo keeps database work and event delivery on the request path.


## Reorganized source architecture

- `backend/patterns/{factory,decorator,singleton,strategy,observer}/` contains the five pattern implementations. The reusable Observer code depends on `backend/shared/` and records publications through the monitor. The reusable Strategy and Observer build target, `printora_queue_patterns`, has no Admin or SQLite dependency.
- `backend/admin/AdminObservers.{hpp,cpp}` contains the administrator-specific observers. `printora_admin_observers` uses SQLite for its notification feed and uses the reusable Observer interface. `StudentNotificationObserver` stays in `backend/campus/CampusService.{hpp,cpp}`, where it delegates to the campus notification service.
- `backend/patterns/singleton/PrintQueueManager.{hpp,cpp}` owns an `OrderRepository`, invokes `PricingService`, and publishes through the non-owning `IOrderEvents` contract. Neither the repository nor the publisher depends on Admin routes. `backend/main.cpp` assembles the concrete implementation and owns the request-time observer lifetimes.
- `backend/shared/` remains the authoritative home of `IOrderService`, `IOrderEvents`, `Order`, and `OrderEvent`. Tests are still organized under `backend/tests/core/` and `backend/tests/admin/`.
- `backend/admin/`, `backend/student/`, `backend/auth/`, and `backend/campus/` handle application-specific concerns. `backend/database/` handles SQLite and `backend/monitor/` owns instrumentation. The browser portals share `frontend/shared/`.

The following are the exact additional signatures relevant to the UML:

```cpp
// PrintQueueManager
Order createOrder(const std::string& studentName, const std::string& title,
                  OrderType type, int pages, int copies, bool urgent,
                  const std::vector<PrintService>& services,
                  const std::optional<OrderOwner>& owner = {});
std::optional<Order> getOrderById(const std::string& id) const;
std::optional<Order> getStudentOrder(const std::string& id, std::int64_t owner) const;
std::vector<Order> listStudentOrders(std::int64_t owner) const;
std::vector<Order> listOrders() const override;

// CampusService
std::vector<Order> queue(const IOrderService& service, const std::string& campus,
                         const std::string& strategy) const;

// DashboardObserver / NotificationObserver / StudentNotificationObserver
void update(const OrderEvent& event) override;
```

**Required UML and report updates:** Update package diagrams, source references, and build-target references to reflect the moved files and the separate `printora_queue_patterns` and `printora_admin_observers` targets. Replace the old `backend/core/` package for the Singleton with `backend/patterns/singleton/`. Show the publisher and observer interface in `patterns/observer`, the two concrete admin observers in `admin`, and the student observer in `campus`. Existing class inheritance, ownership, public signatures, and runtime sequence diagrams remain valid. In particular, `OrderEventPublisher` aggregates non-owning observer pointers, `AdminModule` owns its publisher and admin observers by value, and `StudentNotificationObserver` borrows a `CampusService&`.

The reorganization moved nine backend source files and this document. It removed the three empty former source directories. The earlier handoff, old builds, and backups were already archived outside the project. No business logic or third-party files changed during this reorganization.

## Persistence update for the academic report

Update the deployment/dependency diagram to show Patterns Monitor using SQLite, and the ERD to include the three version 3 tables. In the monitor sequence, a real quote or order operation accumulates events, then commits the events and updated counters together. Reading the monitor does not record an event. The five pattern participant relationships remain as documented above. Remove references to a server-session reset or a legacy campus option.

## Patterns Monitor

`backend/monitor/PatternMonitor.{hpp,cpp}` stores counters and the latest 200 events in three SQLite tables defined in `database/monitor_v3.sql`. Each quote, order creation, or status update batches its monitor events in one transaction. Events have monotonic IDs and UTC timestamps recorded when the operation runs. The five counter rows are independent of trimming. A campus/strategy checkpoint caches the last sorted queue fingerprint to suppress unchanged schedules across restarts. Monitoring records real creator/decorator operations, quote versus creation context, completed database writes through the singleton, campus scheduling and strategy changes, and separate Observer publish and delivery records. Repeated identical schedules are suppressed. An attempted business action can produce genuine pricing instrumentation before later validation or persistence fails; committed operations have their own events.

`GET /api/admin/pattern-events` requires an administrator. Optional pattern filtering affects the returned events; counters remain cumulative for the selected database. `frontend/admin/pattern-monitor.js` provides filtering, text search, manual refresh, pause/resume, and three-second polling. Reads do not create execution events. Events exclude passwords, tokens, email addresses, and student names. Counters and retained events survive server restart. Unavailable monitor storage returns HTTP 503 from the monitor endpoint. A failed monitor write rolls back its event and counter changes without rolling back the corresponding business operation.

## Data and security

| Source | Tables and relationships |
|---|---|
| `database/schema.sql` | `orders` has a generated unique external ID and integer totals. `order_services` has an order foreign key, ordered positions, and unique services per order. |
| `database/auth_v1.sql` | `users`, `sessions`, `campuses`, and `faculties`; adds nullable account, campus, and faculty references to orders. Account ID, username, and email constraints prevent duplicates. Accounts enforce the campus/faculty pair. |
| `database/campus_v2.sql` | Active account state, `campus_strategies` per campus, and `student_notifications` tied to the owner and order. |
| `backend/admin/AdminObservers.cpp` | Startup creates `admin_notifications` if absent. It is a shared feed of the latest 20 records. Its stored order ID is a display reference; it has no foreign-key relationship to orders. |
| `database/monitor_v3.sql` | Adds `pattern_monitor_events`, `pattern_monitor_counters`, and `pattern_monitor_queue_state` for persistent diagnostic state. |
| SQLite internal table | `sqlite_sequence` supports AUTOINCREMENT. |

Order, account, and notification writes use bound SQL parameters. Multi-step mutations use transactions and rollback. The HTTP tests verify foreign ownership boundaries, invalid state transitions, campus/faculty selection, notification ownership, session expiry and revocation, authenticated role checks, and rejection of cross-origin or unmarked writes. Browser rendering of user-supplied titles was verified as text. The normal database was checked read-only: integrity was OK, zero foreign-key violations, three accounts and six orders. Its SHA-256 matched the pre-audit value.

`backend/auth/PasswordService.cpp` uses Windows BCrypt PBKDF2-HMAC-SHA256 with 600,000 iterations and random 16-byte salts; session tokens are random 32-byte values with only hashes stored. Session cookies are HttpOnly and SameSite=Strict and expire after 12 hours. The server binds to loopback and requires the expected localhost Host, same-origin mutation policy, and explicit request marker. Public signup creates student accounts only. The demo does not verify university enrollment against a campus identity provider.

## Reported issues and verification

- **Last Order Date.** `backend/auth/UserRepository.cpp` selects `MAX(o.created_at)` by student owner; `backend/campus/CampusRoutes.cpp` returns the timestamp or null; `frontend/admin/admin.js` formats the date or displays a dash. Both cases were reproduced correctly on a fresh build.
- **Notification clearing.** The previous 404 was caused by serving current frontend assets from an older executable that lacked mutation routes. Current student clear uses `POST /api/student/notifications/clear`; mark read uses `PATCH /api/student/notifications/<id-or-all>/read`. Admin clear and mark read use `POST /api/admin/notifications/clear` and `POST /api/admin/notifications/read`. Bulk bodies are `{"ids":[...]}` or `{"all":true}`. The audit verified deletion and read controls, unread state, role and owner boundaries, and persistence across reload/relogin/restart without deleting orders or accounts.
- **Branding.** Edge verified the opening paths match the handwritten SVG; the sidebar ECU PNG is transparent, above the divider, and no topbar watermark renders. The student screen was checked in both theme states; admin screens and status badges were checked in the browser.

## Build and results

C++17, MSVC 19.44.35228.0 x64, Visual Studio 2022, Windows SDK SQLite, CMake, and Ninja. Crow and standalone Asio headers and license files are vendored. Frontend technology is HTML, CSS, vanilla JavaScript, and SVG.

- Reorganized workspace build: 40 Ninja steps, **11/11 CTest targets passed**.
- Reorganized independent submission copy: 40 Ninja steps, **11/11 CTest targets passed** with no supplied database or build artifacts.
- JavaScript: **8/8** files passed syntax checks.
- Four HTTP test targets cover student endpoints, integrated portals, account boundaries, and campus services. The fifth HTTP target checks authenticated Patterns Monitor behavior. Six other CTest targets cover contracts, pricing, repository, queue manager, admin patterns, and auth.
- The preceding submission audit exercised interactive administrator provisioning. For the reorganization, browser verification uses the independent Release build, a temporary administrator fixture, and real student signup.
- Edge at 1440 px and 390 px exercised both portals, including signup and campus-dependent faculties; login/logout; live quotes; document, presentation and poster controls; services and urgency; receipt print CSS and confirmation; ownership-based order list and search; tracking and status polling; profiles; admin queue strategies; student directory and nested details; account status styling; campus analytics; notification actions and persistence; and Monitor filtering, search, manual refresh, pause/resume and automatic refresh. The audit used HTTP automation for malformed inputs, disabled-account login and revocation, campus strategy independence, and security boundaries. Browser print CSS was exercised without sending output to a physical printer.

Reorganization evidence is under `Printora-reorganization-evidence/` in the Windows temporary directory outside the project. It includes both Release and CTest logs, JavaScript syntax checks, browser results and screenshots, a submission-file comparison, and the database integrity check.


## Monitor persistence validation

Both MSVC x64 Release builds completed all 40 Ninja steps and passed all 11 CTest targets. A test starts on a version 2 fixture, confirms migration on startup, saves and reloads real events and counters, exercises all five patterns, and reaches 222 Decorator executions with 200 stored events. It injects a counter-update failure to verify that SQLite rolls back the entire monitor batch while a real order creation and status update still succeed. An unchanged campus queue remains deduplicated across restart. Browser verification checks the administrator-only endpoint, filtering/search, manual and live refresh, notifications, both portals, and the persisted monitor after an actual server restart.

The normal database migrated from version 2 to version 3 after a validated external backup. Every pre-existing table matched that backup row for row, including all three accounts and six orders. No unowned orders were found. SQLite integrity passed and the foreign-key check returned zero violations. The previous program had no recoverable structured monitor event log, so the new history starts empty.

Three back-to-back trials per build used fresh SQLite databases and identical loopback HTTP workloads. Times include HTTP response decoding and use milliseconds. Memory is the median process measurement after each trial's workload.

| Metric | Before median / p95 | After median / p95 |
|---|---:|---:|
| Four-event quote, 210 requests | 1.84 / 3.37 ms | 8.82 / 17.84 ms |
| Create order, 90 requests | 19.50 / 30.96 ms | 28.42 / 44.47 ms |
| Repeated queue read, 105 requests | 3.50 / 5.29 ms | 6.44 / 9.92 ms |
| Monitor read with 200 events, 105 requests | 5.17 / 8.28 ms | 11.87 / 18.76 ms |
| Loaded working set | 8.96 MiB | 9.08 MiB |
| Loaded private memory | 3.35 MiB | 3.42 MiB |

Persistence adds measurable local SQLite latency. The benchmark covers a single loopback client on the audit machine and does not characterize concurrent deployment. Logs and screenshots are in `Printora-monitor-final-evidence/` under Windows Temp, outside the source tree.
## Submission boundary and limitations

Submit the root build and documentation files, `backend/`, `frontend/`, `docs/`, the SQL files in `database/`, `scripts/`, and the vendored headers and licenses in `third_party/`. Add the academic report when provided. The workspace has no Git work tree or history to inspect; the exclusion rules were exercised with an isolated Git metadata directory. The normal database, local builds, personal configuration, development screenshots, and archived source are outside the submission set.

The app supports Windows x64 classroom use over loopback HTTP. Production hosting would require HTTPS, Secure cookies, operational controls, and a separate security review. The admin feed is shared. Monitor counters are cumulative and its retained history is limited to 200 events. Campus choices are seeded and the project does not upload print files, process payments, or drive physical printers.
