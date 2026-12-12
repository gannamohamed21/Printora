param([Parameter(Mandatory = $true)][string]$Server,
      [Parameter(Mandatory = $true)][string]$Fixture, [switch]$Integration, [switch]$AuthChecks, [switch]$CampusChecks, [switch]$MonitorChecks)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Net.Http

function Assert-Result($Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

$testDir = Join-Path ([IO.Path]::GetTempPath()) ('printora-http-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testDir | Out-Null
$database = Join-Path $testDir 'orders.db'
$stdout = Join-Path $testDir 'server.out'
$stderr = Join-Path $testDir 'server.err'
$script:serverProcess = $null
$clientHandler = [Net.Http.HttpClientHandler]::new()
$clientHandler.UseProxy = $false
$clientHandler.UseCookies = $false
$clientHandler.AllowAutoRedirect = $false
$client = [Net.Http.HttpClient]::new($clientHandler)
$client.Timeout = [TimeSpan]::FromSeconds(2)

function Invoke-Api([string]$Method, [string]$Path, [string]$Body = '', [string]$Cookie, [string]$Origin, [switch]$NoMarker) {
    $request = [Net.Http.HttpRequestMessage]::new([Net.Http.HttpMethod]::new($Method), "$baseUrl$Path")
    $request.Headers.Host = "localhost:$port"
    try {
        if (!$PSBoundParameters.ContainsKey('Cookie')) {
            $Cookie = if ($Path.StartsWith('/api/admin/')) { $adminCookie } else { $studentCookie }
        }
        if ($Cookie) { $request.Headers.Add('Cookie',$Cookie) }
        if ($Origin) { $request.Headers.Add('Origin',$Origin) }
        if ($Method -in @('POST', 'PUT', 'PATCH')) {
            if (!$NoMarker) { $request.Headers.Add('X-Printora-Request','1') }
            $request.Content = [Net.Http.StringContent]::new($Body, [Text.Encoding]::UTF8, 'application/json')
        }
        $response = $client.SendAsync($request).GetAwaiter().GetResult()
        try {
            $raw = $response.Content.ReadAsStringAsync().GetAwaiter().GetResult()
            Assert-Result ($response.Content.Headers.ContentType.MediaType -eq 'application/json') "Expected JSON from $Method $Path. Received $raw"
            return [pscustomobject]@{
                Status = [int]$response.StatusCode
                Json = ConvertFrom-Json -InputObject $raw
                Raw = $raw
                Cookie = if ($response.Headers.Contains('Set-Cookie')) { ($response.Headers.GetValues('Set-Cookie') | Select-Object -First 1) }
            }
        } finally {
            $response.Dispose()
        }
    } catch {
        throw "Request failed for $Method $Path. $($_.Exception.Message)"
    } finally {
        $request.Dispose()
    }
}

function Start-TestServer {
    $startOptions = @{
        FilePath = $Server
        ArgumentList = @(('"' + $database + '"'), "$port")
        WorkingDirectory = Split-Path -Parent $Server
        WindowStyle = 'Hidden'
        PassThru = $true
        RedirectStandardOutput = $stdout
        RedirectStandardError = $stderr
    }
    $script:serverProcess = Start-Process @startOptions
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        if ($script:serverProcess.HasExited) {
            throw "The server exited during startup. $(Get-Content -LiteralPath $stderr -Raw)"
        }
        try {
            $probe = Invoke-Api GET '/api/campuses'
            if ($probe.Status -eq 200 -and $probe.Json.campuses.Count -eq 2) {
                return
            }
        } catch [Net.Http.HttpRequestException] {
            # The process may still be opening the listener.
        }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    throw 'Timed out waiting for the student API server.'
}

function Stop-TestServer {
    if ($script:serverProcess) {
        if (-not $script:serverProcess.HasExited) {
            Stop-Process -InputObject $script:serverProcess
        }
        $script:serverProcess.WaitForExit()
        $script:serverProcess.Dispose()
        $script:serverProcess = $null
    }
}

function Test-AccountBoundaries {
    $other = $signup.Clone()
    $other.full_name = 'Second Student'
    $other.email = 'second@example.test'
    $other.username = 'secondstudent'
    $other.student_id = '000002'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($other | ConvertTo-Json -Compress)).Status -eq 201) 'Second registration failed.'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($signup | ConvertTo-Json -Compress)).Status -eq 409) 'Duplicate registration succeeded.'
    $duplicateEmail = $other.Clone()
    $duplicateEmail.email = 'TEST@EXAMPLE.TEST'
    $duplicateEmail.student_id = '000003'
    $duplicateEmail.username = 'uniqueuser'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($duplicateEmail | ConvertTo-Json -Compress)).Status -eq 409) 'Case-insensitive email uniqueness failed.'
    $other.faculty_id = 'computers'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($other | ConvertTo-Json -Compress)).Status -eq 400) 'Invalid campus/faculty accepted.'
    $other.role = 'admin'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($other | ConvertTo-Json -Compress)).Status -eq 400) 'Public signup accepted a role.'
    $wrong = @{ email = $signup.email; password = [guid]::NewGuid().ToString() } | ConvertTo-Json -Compress
    Assert-Result ((Invoke-Api POST '/api/auth/login' $wrong -Cookie '').Status -eq 401) 'Incorrect password accepted.'
    Assert-Result ((Invoke-Api GET '/api/student/orders' -Cookie '').Status -eq 401) 'Anonymous history was exposed.'
    Assert-Result ((Invoke-Api GET '/api/admin/queue' -Cookie $studentCookie).Status -eq 403) 'Student could access admin queue.'
    Assert-Result ((Invoke-Api GET '/api/admin/updates' -Cookie '').Status -eq 401) 'Anonymous observer access.'
    $page = $client.GetAsync("$baseUrl/admin/index.html").GetAwaiter().GetResult()
    try { Assert-Result ([int]$page.StatusCode -eq 303) 'Direct navigation exposed the admin page.' }
    finally { $page.Dispose() }
    $body = '{"title":"Ownership test","type":"document","pages":1,"copies":1,"services":[],"urgent":false,"student_name":"Forged","student_user_id":99,"campus_id":"nasr_city","faculty_id":"law"}'
    Assert-Result ((Invoke-Api POST '/api/orders' $body -Origin 'https://example.test').Status -eq 403) 'Cross-origin order accepted.'
    Assert-Result ((Invoke-Api POST '/api/orders' $body -NoMarker).Status -eq 403) 'A write without the CSRF header was accepted.'
    $created = Invoke-Api POST '/api/orders' $body
    Assert-Result ($created.Status -eq 201 -and $created.Json.student_name -eq $signup.full_name) 'Order trusted forged identity.'
    $secondLogin = @{ email = $other.email; password = $password } | ConvertTo-Json -Compress
    $secondCookie = (Invoke-Api POST '/api/auth/login' $secondLogin -Cookie '').Cookie.Split(';')[0]
    Assert-Result ((Invoke-Api GET "/api/orders/$($created.Json.id)" -Cookie $secondCookie).Status -eq 404) 'Order visible to another student.'
    Assert-Result ((Invoke-Api GET '/api/orders/ORD-1001').Status -eq 404) 'Legacy order visible to a student.'
    Assert-Result ((Invoke-Api GET '/api/admin/orders').Json.orders.Count -eq 1) 'Admin history exposed an unowned order.'
    Assert-Result ((Invoke-Api PATCH '/api/admin/orders/ORD-1001/status' '{"status":"printing"}').Status -eq 404) 'Admin status route exposed an unowned order.'
    $directory = Invoke-Api GET '/api/admin/students'
    Assert-Result ($directory.Status -eq 200 -and $directory.Json.students.Count -eq 2 -and
        ($directory.Json.students | Where-Object student_id -eq $signup.student_id).order_count -eq 1 -and
        $directory.Raw -notmatch 'password|token|salt') 'Student directory exposed secrets or incorrect ownership.'
    Assert-Result ((Invoke-Api POST '/api/auth/logout' -Cookie $secondCookie).Status -eq 200) 'Logout failed.'
    Assert-Result ((Invoke-Api GET '/api/auth/me' -Cookie $secondCookie).Status -eq 401) 'Logged-out session still valid.'
    Stop-TestServer
    Start-TestServer
    $fresh = Invoke-Api POST '/api/auth/login' (@{ email = $signup.email; password = $password } | ConvertTo-Json -Compress) -Cookie ''
    $history = Invoke-Api GET '/api/student/orders' -Cookie $fresh.Cookie.Split(';')[0]
    Assert-Result ($history.Status -eq 200 -and $history.Json.orders.Count -eq 1 -and
        $history.Json.orders[0].id -eq $created.Json.id) 'Account history did not persist after restart.'
    & $Fixture --expire-fixture $database
    Assert-Result ($LASTEXITCODE -eq 0) 'Could not expire temporary sessions.'
    Assert-Result ((Invoke-Api GET '/api/auth/me' -Cookie $fresh.Cookie.Split(';')[0]).Status -eq 401) 'Expired session still had HTTP access.'
    for ($index = 0; $index -lt 11; $index++) {
        Assert-Result ((Invoke-Api POST '/api/auth/login' '{}').Status -eq 400) 'Incorrect validation before rate limit.'
    }
    Assert-Result ((Invoke-Api POST '/api/auth/login' '{}').Status -eq 429) 'Login rate limit was not enforced.'
    Write-Output 'Authentication, authorization, CSRF, ownership, migration, logout and restart checks passed.'
}

function Test-IntegratedPortals {
    foreach ($asset in @('/', '/student/', '/student/student.js', '/admin/', '/admin/queue.html',
                         '/admin/history.html', '/admin/admin.js', '/admin/admin-api.js', '/admin/admin.css',
                         '/shared/theme.css', '/shared/printora.svg', '/shared/favicon.svg')) {
        $request = [Net.Http.HttpRequestMessage]::new([Net.Http.HttpMethod]::Get,"$baseUrl$asset")
        $request.Headers.Host = "localhost:$port"
        if ($asset.StartsWith('/admin/')) { $request.Headers.Add('Cookie',$adminCookie) }
        if ($asset.StartsWith('/student/')) { $request.Headers.Add('Cookie',$studentCookie) }
        $response = $client.SendAsync($request).GetAwaiter().GetResult()
        try { Assert-Result ([int]$response.StatusCode -eq 200) "Missing portal asset $asset" }
        finally { $response.Dispose(); $request.Dispose() }
    }
    $fixtures = @(
        @{ title = 'A'; pages = 20; copies = 2; urgent = $false },
        @{ title = 'B'; pages = 10; copies = 1; urgent = $false },
        @{ title = 'C'; pages = 30; copies = 1; urgent = $true }
    )
    $orderIds = @{}
    foreach ($fixture in $fixtures) {
        $payload = $fixture + @{ student_name = 'Integration test'; type = 'document'; services = @() }
        $created = Invoke-Api POST '/api/orders' ($payload | ConvertTo-Json -Compress)
        Assert-Result ($created.Status -eq 201) "Failed to create order $($fixture.title)"
        $orderIds[$fixture.title] = $created.Json.id
    }
    $orders = Invoke-Api GET '/api/admin/orders'
    Assert-Result ($orders.Status -eq 200 -and ($orders.Json.orders.title -join ',') -eq 'C,B,A') 'Admin history did not show all three orders newest first.'
    foreach ($strategy in @('fifo', 'sjf', 'urgent_first')) {
        $expected = @{ fifo = 'A,B,C'; sjf = 'B,C,A'; urgent_first = 'C,A,B' }[$strategy]
        $changed = Invoke-Api PUT '/api/admin/strategy' ('{"campus_id":"heliopolis","strategy":"' + $strategy + '"}')
        $queue = Invoke-Api GET '/api/admin/queue'
        Assert-Result ($changed.Status -eq 200 -and $queue.Json.strategy -eq $strategy -and
            ($queue.Json.orders.title -join ',') -eq $expected) "Incorrect $strategy queue."
        Write-Output "$strategy -> $expected"
    }
    $updates = (Invoke-Api GET '/api/admin/updates').Json
    Assert-Result ($updates.revision -eq 3 -and $updates.notifications.Count -eq 3 -and
        $updates.notifications[0].message -eq "$($orderIds.A) was added to the queue") 'Created events missing.'

    $statusPath = "/api/admin/orders/$($orderIds.A)/status"
    foreach ($body in @('{', '[]', '{"status":1}')) {
        Assert-Result ((Invoke-Api PATCH $statusPath $body).Status -eq 400) 'Malformed status request should return 400.'
    }
    foreach ($body in @('{', 'null', '{"strategy":{}}')) {
        Assert-Result ((Invoke-Api PUT '/api/admin/strategy' $body).Status -eq 400) 'Malformed strategy request should return 400.'
    }
    Assert-Result ((Invoke-Api PATCH $statusPath '{"status":"ready"}').Status -eq 409) 'Skipped status should return 409.'
    Assert-Result ((Invoke-Api PATCH '/api/admin/orders/ORD-999999/status' '{"status":"printing"}').Status -eq 404) 'Unknown order should return 404.'
    Assert-Result ((Invoke-Api GET '/api/admin/updates').Json.revision -eq 3) 'Invalid operations published an event.'

    $revision = 3
    foreach ($status in @('printing', 'ready', 'completed')) {
        $changed = Invoke-Api PATCH $statusPath ('{"status":"' + $status + '"}')
        $tracked = Invoke-Api GET "/api/orders/$($orderIds.A)"
        $updates = (Invoke-Api GET '/api/admin/updates').Json
        $revision++
        Assert-Result ($changed.Status -eq 200 -and $changed.Json.ok -and $tracked.Json.status -eq $status) "Student tracking did not show $status."
        Assert-Result ($updates.revision -eq $revision -and $updates.notifications.Count -eq $revision -and
            $updates.notifications[-1].message -eq "$($orderIds.A) is $status") "Observer state did not reflect $status."
    }
    $stats = (Invoke-Api GET '/api/admin/stats').Json
    Assert-Result ($stats.total_orders -eq 3 -and $stats.pending -eq 2 -and $stats.completed -eq 1 -and
        $stats.revenue_piastres -eq 2000) 'Completed revenue or counts are wrong.'
    Stop-TestServer
    Start-TestServer
    $reopened = (Invoke-Api GET '/api/admin/orders').Json.orders
    Assert-Result ($reopened.Count -eq 3 -and ($reopened | Where-Object id -eq $orderIds.A).status -eq 'completed') 'Order persistence after restart failed.'
    Write-Output 'Admin and student integration passed, including events, 2000 piastres of completed revenue, and restart persistence.'
}

function Test-CampusServices {
    $other = $signup.Clone()
    $other.campus_id='nasr_city'; $other.faculty_id='computers'; $other.email='nasr@example.test'
    $other.student_id='000002'; $other.username='nasrstudent'; $other.full_name='Nasr Test'
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($other | ConvertTo-Json -Compress)).Status -eq 201) 'Nasr City registration failed.'
    $otherLogin = @{email=$other.email;password=$password} | ConvertTo-Json -Compress
    $otherCookie = (Invoke-Api POST '/api/auth/login' $otherLogin -Cookie '').Cookie.Split(';')[0]
    $newStudent = (Invoke-Api GET '/api/admin/students?search=000002').Json.students[0]
    Assert-Result ($newStudent.order_count -eq 0 -and $newStudent.PSObject.Properties['last_order_at'] -and
        $null -eq $newStudent.last_order_at) 'Student without orders should have a null last order date.'
    $jobs = @(
        @{ title='Long'; pages=25; cookie=$studentCookie },
        @{ title='Short'; pages=2; cookie=$studentCookie },
        @{ title='Nasr'; pages=1; cookie=$otherCookie }
    )
    $ids=@{}
    foreach ($job in $jobs) {
        $payload = @{ title=$job.title; pages=$job.pages; copies=1; type='document'; urgent=$false; services=@('binding') }
        $created = Invoke-Api POST '/api/orders' ($payload | ConvertTo-Json -Compress) -Cookie $job.cookie
        Assert-Result ($created.Status -eq 201) 'Campus order creation failed.'
        $ids[$job.title]=$created.Json.id
    }
    Assert-Result ((Invoke-Api PUT '/api/admin/strategy' '{"strategy":"sjf"}').Status -eq 400) 'Campus was not required.'
    Assert-Result ((Invoke-Api PUT '/api/admin/strategy' '{"campus_id":"heliopolis","strategy":"sjf"}').Status -eq 200) 'Could not change Heliopolis strategy.'
    Assert-Result ((Invoke-Api PUT '/api/admin/strategy' '{"campus_id":"nasr_city","strategy":"urgent_first"}').Status -eq 200) 'Could not change Nasr City strategy.'
    $heliopolis = (Invoke-Api GET '/api/admin/queue?campus_id=heliopolis&faculty_id=physical_therapy').Json
    $nasr = (Invoke-Api GET '/api/admin/queue?campus_id=nasr_city').Json
    Assert-Result ($heliopolis.strategy -eq 'sjf' -and ($heliopolis.orders.title -join ',') -eq 'Short,Long' -and
        $nasr.strategy -eq 'urgent_first' -and ($nasr.orders.title -join ',') -eq 'Nasr') 'Queues are not independent or faculty altered positions.'
    Assert-Result ((Invoke-Api GET "/api/orders/$($ids.Long)").Json.queue_position -eq 2 -and
        (Invoke-Api GET "/api/orders/$($ids.Nasr)" -Cookie $otherCookie).Json.queue_position -eq 1) 'Incorrect student positions.'
    Assert-Result ((Invoke-Api GET '/api/admin/orders?campus_id=nasr_city').Json.orders.Count -eq 1) 'Campus order filter failed.'
    Assert-Result ((Invoke-Api GET '/api/admin/stats?campus_id=heliopolis&faculty_id=computers').Status -eq 400) 'Invalid faculty filter accepted.'
    Assert-Result ((Invoke-Api GET '/api/admin/stats?faculty_id=engineering').Json.total_orders -eq 2) 'Faculty statistics are incorrect.'
    foreach ($route in @('orders','queue','stats','analytics')) {
        Assert-Result ((Invoke-Api GET "/api/admin/$($route)?campus_id=legacy").Status -eq 400) 'Obsolete campus filter was accepted.'
    }
    Assert-Result ((Invoke-Api GET '/api/admin/stats').Json.total_orders -eq 3) 'Admin statistics included an unowned order.'
    Assert-Result ((Invoke-Api GET '/api/admin/students?campus_id=nasr_city&faculty_id=computers&search=nasrstudent').Json.students.Count -eq 1) 'Student filter failed.'
    Assert-Result ((Invoke-Api GET '/api/admin/students/000002/orders').Json.orders.Count -eq 1) 'Admin student history failed.'
    $students = (Invoke-Api GET '/api/admin/students').Json.students
    foreach ($student in $students) {
        $history = (Invoke-Api GET "/api/admin/students/$($student.student_id)/orders").Json.orders
        $latest = ($history.created_at | Sort-Object -Descending | Select-Object -First 1)
        Assert-Result ($student.last_order_at -ceq $latest) 'Last order date did not match the latest owned order.'
    }
    Assert-Result ((Invoke-Api GET '/api/student/orders').Json.orders.Count -eq 2) 'Student dashboard source included unrelated orders.'
    $notice = (Invoke-Api GET '/api/student/notifications').Json
    Assert-Result ($notice.unread_count -eq 2 -and $notice.notifications.Count -eq 2) 'Created notifications missing.'
    $readPath = "/api/student/notifications/$($notice.notifications[0].id)/read"
    Assert-Result ((Invoke-Api PATCH $readPath -Cookie $otherCookie).Status -eq 404) 'Cross-account notification was changed.'
    Assert-Result ((Invoke-Api PATCH $readPath).Status -eq 200 -and
        (Invoke-Api GET '/api/student/notifications').Json.unread_count -eq 1) 'Read status did not change.'
    foreach ($status in @('printing','ready','completed')) {
        Assert-Result ((Invoke-Api PATCH "/api/admin/orders/$($ids.Long)/status" ('{"status":"' + $status + '"}')).Status -eq 200) 'Status update failed.'
    }
    Assert-Result ((Invoke-Api GET "/api/orders/$($ids.Long)").Raw -notmatch 'queue_position') 'A completed order still shows a pending position.'
    $analytics = (Invoke-Api GET '/api/admin/analytics?faculty_id=engineering').Json.campuses | Where-Object campus_id -eq 'heliopolis'
    Assert-Result ($analytics.pending_orders -eq 1 -and $analytics.completed_orders -eq 1 -and
        $analytics.completed_value_piastres -eq 2000 -and $analytics.services.binding -eq 2 -and
        $analytics.print_types.document -eq 2 -and $analytics.orders_per_faculty.engineering -eq 2) 'Campus analytics did not match orders.'
    Assert-Result ((Invoke-Api PATCH '/api/admin/students/000002/status' '{"active":false}').Status -eq 200) 'Disable failed.'
    Assert-Result ((Invoke-Api GET '/api/auth/me' -Cookie $otherCookie).Status -eq 401 -and
        (Invoke-Api POST '/api/auth/login' $otherLogin -Cookie '').Status -eq 401) 'Disabled student retained access.'
    Assert-Result ((Invoke-Api PATCH '/api/admin/students/000002/status' '{"active":true}').Status -eq 200 -and
        (Invoke-Api POST '/api/auth/login' $otherLogin -Cookie '').Status -eq 200) 'Reactivation failed.'
    Stop-TestServer
    Start-TestServer
    Assert-Result ((Invoke-Api GET '/api/admin/queue?campus_id=heliopolis').Json.strategy -eq 'sjf' -and
        (Invoke-Api GET '/api/admin/queue?campus_id=nasr_city').Json.strategy -eq 'urgent_first') 'Strategy did not survive restart.'
    $notice = (Invoke-Api GET '/api/student/notifications').Json
    Assert-Result ($notice.notifications.Count -eq 5 -and $notice.unread_count -eq 4 -and
        $notice.notifications[0].status -eq 'completed') 'Status notifications did not persist.'
    Assert-Result ((Invoke-Api PATCH '/api/student/notifications/all/read').Status -eq 200 -and
        (Invoke-Api GET '/api/student/notifications').Json.unread_count -eq 0) 'Mark-all-read failed.'
    $clear = '/api/student/notifications/clear'
    $otherCookie = (Invoke-Api POST '/api/auth/login' $otherLogin -Cookie '').Cookie.Split(';')[0]
    $otherNotice = (Invoke-Api GET '/api/student/notifications' -Cookie $otherCookie).Json.notifications[0]
    Assert-Result ((Invoke-Api POST $clear '{"all":true}' -Cookie '').Status -eq 401) 'Anonymous notification clear succeeded.'
    Assert-Result ((Invoke-Api POST $clear '{"ids":[]}').Status -eq 400) 'An empty selection was accepted.'
    Assert-Result ((Invoke-Api POST $clear '{"ids":[1.1]}').Status -eq 400) 'A fractional notification ID was accepted.'
    Assert-Result ((Invoke-Api POST $clear ('{"ids":[' + $otherNotice.id + ']}')).Status -eq 200 -and
        (Invoke-Api GET '/api/student/notifications' -Cookie $otherCookie).Json.notifications.Count -eq 1) 'Another student''s notification was removed.'
    $mine = (Invoke-Api GET '/api/student/notifications').Json.notifications
    $selected = @{ids=@($mine[0].id,$mine[1].id)} | ConvertTo-Json -Compress
    Assert-Result ((Invoke-Api POST $clear $selected).Status -eq 200 -and
        (Invoke-Api GET '/api/student/notifications').Json.notifications.Count -eq 3) 'Clear selected removed the wrong notifications.'
    Assert-Result ((Invoke-Api POST $clear '{"all":true}').Status -eq 200 -and
        (Invoke-Api GET '/api/student/notifications').Json.notifications.Count -eq 0) 'Clear all did not empty the student feed.'

    $adminClear = '/api/admin/notifications/clear'
    Assert-Result ((Invoke-Api POST $adminClear '{"all":true}' -Cookie $studentCookie).Status -eq 403) 'A student cleared the admin feed.'
    Assert-Result ((Invoke-Api PATCH "/api/admin/orders/$($ids.Short)/status" '{"status":"printing"}').Status -eq 200) 'Admin clear notification fixture failed.'
    $adminNotices = (Invoke-Api GET '/api/admin/updates').Json
    Assert-Result ($adminNotices.notifications.Count -gt 1) 'Uncleared admin notifications did not survive a restart.'
    $id = $adminNotices.notifications[-1].id
    $adminRead = '/api/admin/notifications/read'
    Assert-Result ((Invoke-Api POST $adminRead '{"all":true}' -Cookie $studentCookie).Status -eq 403) 'A student marked admin notifications read.'
    Assert-Result ((Invoke-Api POST $adminRead ('{"ids":[' + $id + ']}')).Status -eq 200 -and
        (Invoke-Api GET '/api/admin/updates').Json.unread_count -eq ($adminNotices.unread_count - 1)) 'Admin unread count did not update.'
    Assert-Result ((Invoke-Api POST $adminRead '{"all":true}').Status -eq 200 -and
        (Invoke-Api GET '/api/admin/updates').Json.unread_count -eq 0) 'Admin mark all as read failed.'
    Assert-Result ((Invoke-Api POST $adminClear ('{"ids":[' + $id + ']}')).Status -eq 200 -and
        (Invoke-Api GET '/api/admin/updates').Json.notifications.Count -eq ($adminNotices.notifications.Count - 1) -and
        (Invoke-Api GET '/api/student/notifications').Json.notifications.Count -eq 1) 'Admin clearing removed student notifications or left its own notice.'
    Stop-TestServer
    Start-TestServer
    $reopened = (Invoke-Api GET '/api/admin/updates').Json
    Assert-Result ($reopened.notifications.Count -eq ($adminNotices.notifications.Count - 1) -and
        $reopened.unread_count -eq 0 -and $id -notin $reopened.notifications.id) 'Cleared admin notifications or unread flags reappeared.'
    $reopenedStudent = (Invoke-Api GET '/api/student/notifications').Json.notifications
    Assert-Result ($reopenedStudent.Count -eq 1 -and $reopenedStudent[0].order_id -eq $ids.Short) 'Cleared student notifications reappeared.'
    Assert-Result ((Invoke-Api PATCH "/api/admin/orders/$($ids.Short)/status" '{"status":"ready"}').Status -eq 200 -and
        (Invoke-Api POST $adminClear '{"all":true}').Status -eq 200 -and
        (Invoke-Api GET '/api/admin/updates').Json.notifications.Count -eq 0) 'Clear all did not empty the admin feed.'
    Stop-TestServer
    $blockedCleanup = Start-Process -FilePath $Server -ArgumentList @('--cleanup-test-student','admin@printora.test',('"' + $database + '"')) -WindowStyle Hidden -RedirectStandardError $stderr -PassThru -Wait
    Assert-Result ($blockedCleanup.ExitCode -eq 1 -and (Get-Content -LiteralPath $stderr -Raw) -match 'No student account') 'Maintenance command accepted an admin account.'
    'cancel' | & $Server --cleanup-test-student $other.email $database
    Assert-Result ($LASTEXITCODE -eq 1) 'Maintenance command did not require exact confirmation.'
    Start-TestServer
    Assert-Result ((Invoke-Api GET '/api/admin/updates').Json.notifications.Count -eq 0) 'Cleared admin feed reappeared after restart.'
    Assert-Result ((Invoke-Api GET '/api/admin/orders').Json.orders.Count -eq 3 -and
        (Invoke-Api GET '/api/admin/students').Json.students.Count -eq 2) 'Maintenance cancellation changed data.'
}

function Test-PatternMonitor {
    $path = '/api/admin/pattern-events'
    Assert-Result ((Invoke-Api GET $path -Cookie '').Status -eq 401) 'Anonymous monitoring access.'
    Assert-Result ((Invoke-Api GET $path -Cookie $studentCookie).Status -eq 403) 'Student monitoring access.'
    Assert-Result ((Invoke-Api GET "$($path)?pattern=unknown").Status -eq 400) 'Unknown pattern filter accepted.'
    $initial = (Invoke-Api GET $path).Json
    Assert-Result ($initial.scope -eq 'persistent' -and @($initial.events).Count -eq 0) 'Fresh monitor is not empty.'

    $quote = '{"type":"document","pages":4,"copies":1,"services":["color_printing","binding","lamination"]}'
    Assert-Result ((Invoke-Api POST '/api/orders/quote' $quote).Status -eq 200) 'Monitor quote fixture failed.'
    foreach ($type in @('presentation','poster')) {
        Assert-Result ((Invoke-Api POST '/api/orders/quote' $quote.Replace('document',$type)).Status -eq 200) 'Concrete creator was not exercised.'
    }
    $orderBody = '{"title":"Private monitor fixture title","type":"document","pages":4,"copies":1,"services":["color_printing","binding","lamination"],"urgent":false}'
    $created = Invoke-Api POST '/api/orders' $orderBody
    Assert-Result ($created.Status -eq 201) 'Monitor order fixture failed.'
    $id = $created.Json.id
    $status = "/api/admin/orders/$id/status"
    $baseline = (Invoke-Api GET $path).Raw
    Assert-Result ((Invoke-Api PATCH $status '{"status":"completed"}').Status -eq 409) 'Invalid order transition accepted.'
    Assert-Result ((Invoke-Api PATCH '/api/admin/orders/ORD-9999/status' '{"status":"printing"}').Status -eq 404) 'Missing order transition accepted.'
    Assert-Result ((Invoke-Api POST '/api/orders' $orderBody.Replace('"pages":4','"pages":0')).Status -eq 400) 'Invalid order accepted.'
    Assert-Result ((Invoke-Api PUT '/api/admin/strategy' '{"strategy":"bad","campus_id":"heliopolis"}').Status -eq 400) 'Invalid strategy accepted.'
    Assert-Result ((Invoke-Api GET $path).Raw -ceq $baseline) 'Invalid operations or polling recorded false events.'

    Assert-Result ((Invoke-Api PUT '/api/admin/strategy' '{"strategy":"sjf","campus_id":"heliopolis"}').Status -eq 200) 'Strategy change failed.'
    Assert-Result ((Invoke-Api GET '/api/admin/queue?campus_id=heliopolis').Status -eq 200) 'Queue schedule failed.'
    $unchanged = (Invoke-Api GET $path).Raw
    Invoke-Api GET '/api/admin/queue?campus_id=heliopolis' | Out-Null
    Invoke-Api PUT '/api/admin/strategy' '{"strategy":"sjf","campus_id":"heliopolis"}' | Out-Null
    Assert-Result ((Invoke-Api GET $path).Raw -ceq $unchanged) 'Unchanged strategy or queue flooded the monitor.'
    Stop-TestServer
    Start-TestServer
    Invoke-Api GET '/api/admin/queue?campus_id=heliopolis' | Out-Null
    Assert-Result ((Invoke-Api GET $path).Raw -ceq $unchanged) 'An unchanged queue was logged again after restart.'
    Assert-Result ((Invoke-Api PATCH $status '{"status":"printing"}').Status -eq 200) 'Valid status transition failed.'
    $monitor = Invoke-Api GET $path
    $events = $monitor.Json.events
    $counts = $monitor.Json.counters
    Assert-Result ($counts.'Factory Method' -eq 4 -and $counts.Decorator -eq 12 -and $counts.Singleton -eq 2 -and
        $counts.Strategy -eq 2 -and $counts.Observer -eq 8) 'Unexpected pattern execution counts.'
    Assert-Result ((@($events | Where-Object pattern -eq 'Factory Method').class_name | Sort-Object -Unique) -join ',' -eq
        'DocumentCreator,PosterCreator,PresentationCreator') 'Concrete creators were not identified.'
    Assert-Result ((@($events | Where-Object pattern -eq 'Decorator').class_name | Sort-Object -Unique) -join ',' -eq
        'BindingDecorator,ColorPrintingDecorator,LaminationDecorator') 'Concrete decorators were not identified.'
    Assert-Result ((@($events | Where-Object pattern -eq 'Decorator').operation | Sort-Object -Unique) -join ',' -eq
        'Order creation,Price quote') 'Decorator execution contexts were not distinguished.'
    $singleton = @($events | Where-Object pattern -eq 'Singleton')
    Assert-Result (@($singleton | Where-Object { $_.order_id -eq $id -and $_.campus_id -eq 'heliopolis' -and $_.class_name -eq 'PrintQueueManager' }).Count -eq 2) 'Persisted operations lacked singleton metadata.'
    $strategy = @($events | Where-Object pattern -eq 'Strategy')
    Assert-Result ($strategy[0].operation -eq 'Schedule queue' -and $strategy[1].operation -eq 'Change strategy' -and
        $strategy[1].previous_strategy -eq 'fifo' -and
        @($strategy | Where-Object { $_.class_name -eq 'SJFStrategy' -and $_.strategy -eq 'sjf' -and $_.campus_id -eq 'heliopolis' -and $_.pending_count -eq 1 }).Count -eq 2) 'Strategy metadata was incorrect.'
    foreach ($message in @('Order Created','Order Status Changed')) {
        $observer = @($events | Where-Object { $_.pattern -eq 'Observer' -and $_.description -eq $message -and $_.order_id -eq $id })
        Assert-Result (@($observer | Where-Object { $_.operation -eq 'Publish' -and $_.class_name -eq 'OrderEventPublisher' }).Count -eq 1) 'Missing publication.'
        Assert-Result ((@($observer | Where-Object operation -eq 'Deliver').class_name | Sort-Object) -join ',' -eq
            'DashboardObserver,NotificationObserver,StudentNotificationObserver') 'Existing observer deliveries were not recorded.'
    }
    Assert-Result (@($events | Where-Object { $_.id -le 0 -or $_.timestamp -notmatch '^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$' }).Count -eq 0) 'Missing IDs or UTC timestamps.'
    foreach ($secret in @($signup.full_name,$signup.student_id,$signup.email,$signup.username,$password,
            $studentCookie,$adminCookie,'Private monitor fixture title')) {
        Assert-Result (!$monitor.Raw.Contains($secret)) 'Private account or order data appeared in diagnostics.'
    }
    $filtered = (Invoke-Api GET "$($path)?pattern=Factory%20Method").Json
    Assert-Result (@($filtered.events).Count -eq 4 -and $filtered.counters.Singleton -eq 2) 'Pattern filtering changed counters or returned the wrong events.'

    for ($i = 0; $i -lt 70; $i++) {
        Assert-Result ((Invoke-Api POST '/api/orders/quote' $quote).Status -eq 200) 'Quote failed while filling monitor history.'
    }
    $full = (Invoke-Api GET $path).Json
    Assert-Result ($full.history_limit -eq 200 -and @($full.events).Count -eq 200 -and
        $full.events[0].id - $full.events[199].id -eq 199 -and $full.events[199].id -gt 1 -and
        $full.counters.'Factory Method' -eq 74 -and $full.counters.Decorator -eq 222 -and $full.counters.Singleton -eq 2) 'Monitor history or persistent counters are incorrect.'
    for ($i = 1; $i -lt $full.events.Count; $i++) {
        Assert-Result ($full.events[$i-1].id -gt $full.events[$i].id -and
            $full.events[$i-1].timestamp -ge $full.events[$i].timestamp) 'Monitor events are not newest first.'
    }
    & $Fixture --monitor-check $database
    Assert-Result ($LASTEXITCODE -eq 0) 'SQLite did not enforce retention and separate cumulative counters.'
    $beforeRestart = (Invoke-Api GET $path).Raw

    Stop-TestServer
    Start-TestServer
    Assert-Result ((Invoke-Api GET $path).Raw -ceq $beforeRestart) 'Events, timestamps, or counters changed across restart.'
    & $Fixture --monitor-failure $database
    Assert-Result ($LASTEXITCODE -eq 0) 'Could not install test failure.'
    $savedDuringFailure = Invoke-Api POST '/api/orders' $orderBody
    Assert-Result ($savedDuringFailure.Status -eq 201 -and
        (Invoke-Api GET "/api/orders/$($savedDuringFailure.Json.id)").Status -eq 200) 'Monitor failure prevented creating an order.'
    Assert-Result ((Invoke-Api PATCH $status '{"status":"ready"}').Status -eq 200) 'Monitor failure prevented updating an order.'
    Assert-Result ((Invoke-Api GET $path).Raw -ceq $beforeRestart) 'Failed monitor transaction left partial events or counters.'
    & $Fixture --monitor-recover $database
    Assert-Result ($LASTEXITCODE -eq 0) 'Could not restore test monitor.'
    Assert-Result ((Invoke-Api POST '/api/orders/quote' $quote).Status -eq 200 -and
        (Invoke-Api GET $path).Json.counters.'Factory Method' -eq 75) 'Monitor did not recover after failure.'
    $saved = Invoke-Api GET "/api/orders/$id"
    Assert-Result ($saved.Status -eq 200 -and $saved.Json.status -eq 'ready') 'The successful status update during a monitoring failure was not saved.'
    Write-Output 'Pattern monitoring verified with actual requests and a temporary database.'
}

try {
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $port = $listener.LocalEndpoint.Port
    $listener.Stop()
    $baseUrl = "http://127.0.0.1:$port"
    $password = [guid]::NewGuid().ToString() + ' ' + [guid]::NewGuid().ToString()
    $fixtureMode = if ($AuthChecks -or $CampusChecks) { '--legacy-fixture' } else { '--fixture' }
    $password | & $Fixture $fixtureMode $database
    Assert-Result ($LASTEXITCODE -eq 0) 'Could not provision the temporary admin fixture.'
    if ($MonitorChecks) {
        & $Fixture --monitor-v2 $database
        Assert-Result ($LASTEXITCODE -eq 0) 'Could not prepare the pre-monitor SQLite schema.'
    }
    Start-TestServer
    $signup = @{ campus_id = 'heliopolis'; faculty_id = 'engineering'; full_name = 'Test Student'
        student_id = '000001'; email = 'test@example.test'; username = 'teststudent'
        password = $password; confirm_password = $password }
    Assert-Result ((Invoke-Api POST '/api/auth/signup' ($signup | ConvertTo-Json -Compress)).Status -eq 201) 'Fixture signup failed.'
    $login = Invoke-Api POST '/api/auth/login' (@{ email = $signup.email; password = $password } | ConvertTo-Json -Compress)
    Assert-Result ($login.Status -eq 200 -and $login.Json.role -eq 'student' -and $login.Cookie -match 'HttpOnly; SameSite=Strict') 'Student login failed.'
    $studentCookie = $login.Cookie.Split(';')[0]
    $login = Invoke-Api POST '/api/auth/login' (@{ email = 'admin@printora.test'; password = $password } | ConvertTo-Json -Compress) -Cookie ''
    Assert-Result ($login.Status -eq 200 -and $login.Json.role -eq 'admin') 'Admin login failed.'
    $adminCookie = $login.Cookie.Split(';')[0]
    if ($MonitorChecks) {
        Test-PatternMonitor
        return
    }
    if ($CampusChecks) {
        Test-CampusServices
        return
    }
    if ($AuthChecks) {
        Test-AccountBoundaries
        return
    }
    if ($Integration) {
        Test-IntegratedPortals
        return
    }

    $quoteBody = '{"type":"document","pages":10,"copies":2,"services":["color_printing","binding","lamination"]}'
    $quote = Invoke-Api POST '/api/orders/quote' $quoteBody
    Assert-Result ($quote.Status -eq 200 -and $quote.Json.total_piastres -eq 8500 -and
        $quote.Raw -match '"total_piastres"\s*:\s*8500' -and
        $quote.Json.description -eq 'Document + Color Printing + Binding + Lamination') 'Incorrect quote.'
    Write-Output "POST /api/orders/quote -> $($quote.Status) $($quote.Raw)"
    $lines = $quote.Json.service_costs
    $subtotal = $quote.Json.base_piastres + ($lines | Measure-Object -Property cost_piastres -Sum).Sum
    Assert-Result ($quote.Json.base_piastres -eq 1000 -and $subtotal -eq $quote.Json.total_piastres -and
        ($lines.service -join ',') -eq 'color_printing,binding,lamination' -and
        ($lines.cost_piastres -join ',') -eq '2000,1500,4000') 'Incorrect itemized pricing.'
    $baseOnly = Invoke-Api POST '/api/orders/quote' '{"type":"poster","pages":2,"copies":3,"services":[]}'
    Assert-Result ($baseOnly.Status -eq 200 -and $baseOnly.Json.base_piastres -eq 3000 -and
        $baseOnly.Json.total_piastres -eq 3000 -and $baseOnly.Raw -match '"service_costs"\s*:\s*\[\]') 'Incorrect base-only pricing.'
    $presentation = Invoke-Api POST '/api/orders/quote' '{"type":"presentation","pages":3,"copies":2,"services":["lamination","binding"]}'
    Assert-Result ($presentation.Status -eq 200 -and $presentation.Json.base_piastres -eq 600 -and
        ($presentation.Json.service_costs.service -join ',') -eq 'lamination,binding' -and
        ($presentation.Json.service_costs.cost_piastres -join ',') -eq '1200,1500' -and
        $presentation.Json.total_piastres -eq 3300) 'Incorrect presentation pricing or service order.'

    $missing = Invoke-Api GET '/api/orders/ORD-1001'
    Assert-Result ($missing.Status -eq 404 -and $missing.Json.error -eq 'Order not found') 'Quoting should not save an order.'
    Assert-Result ((Invoke-Api GET '/api/admin/updates').Json.revision -eq 0) 'Quoting should not publish an event.'
    Write-Output "GET /api/orders/ORD-1001 before creation -> $($missing.Status) $($missing.Raw)"

    $createBody = '{"student_name":"Test Student","title":"Test notes","type":"document","pages":10,"copies":2,"urgent":false,"services":["color_printing","binding","lamination"],"total_piastres":1,"id":"client-id","status":"completed","created_at":"client-time"}'
    $created = Invoke-Api POST '/api/orders' $createBody
    $order = $created.Json
    Assert-Result ($created.Status -eq 201 -and $order.id -eq 'ORD-1001' -and
        $order.status -eq 'pending' -and $order.total_piastres -eq 8500 -and
        $created.Raw -match '"created_at"\s*:\s*"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z"' -and
        $order.student_name -eq 'Test Student' -and $order.title -eq 'Test notes' -and
        $order.type -eq 'document' -and $order.pages -eq 10 -and $order.copies -eq 2 -and
        $order.urgent -is [bool] -and -not $order.urgent -and
        ($order.services -join ',') -eq 'color_printing,binding,lamination') 'Incorrect saved order.'
    Assert-Result ((Invoke-Api GET '/api/admin/updates').Json.revision -eq 1) 'Expected exactly one Created event.'
    Write-Output "POST /api/orders -> $($created.Status) $($created.Raw)"

    $saved = Invoke-Api GET "/api/orders/$($order.id)"
    Assert-Result ($saved.Status -eq 200 -and $saved.Json.id -eq $order.id -and $saved.Json.queue_position -eq 1) 'Tracking did not return the saved order.'
    Write-Output "GET /api/orders/$($order.id) -> $($saved.Status) $($saved.Raw)"

    $invalidBodies = @(
        '{'
        '{}'
        '{"type":"document","pages":"10","copies":2,"services":[]}'
        '{"type":"document","pages":1.5,"copies":2,"services":[]}'
        '{"type":"document","pages":1001,"copies":2,"services":[]}'
        '{"type":"document","pages":5,"copies":0,"services":[]}'
        '{"type":"document","pages":99999999999999999999999999,"copies":2,"services":[]}'
        '{"type":"unknown","pages":10,"copies":2,"services":[]}'
        '{"type":"document","pages":10,"copies":2,"services":["unknown"]}'
        '{"type":"document","pages":10,"copies":2,"services":["binding","binding"]}'
    )
    foreach ($body in $invalidBodies) {
        $invalid = Invoke-Api POST '/api/orders/quote' $body
        Assert-Result ($invalid.Status -eq 400 -and $invalid.Json.error) "Expected HTTP 400 for $body"
    }
    foreach ($body in @($createBody.Replace('"urgent":false', '"urgent":"false"'),
                        $createBody.Replace('"Test notes"', '" "'),
                        $createBody.Replace('"Test notes"', 'null'))) {
        $invalid = Invoke-Api POST '/api/orders' $body
        Assert-Result ($invalid.Status -eq 400 -and $invalid.Json.error) "Expected HTTP 400 for $body"
    }
    Assert-Result ((Invoke-Api POST '/api/orders/quote' $quoteBody).Status -eq 200) 'The server did not recover after invalid requests.'
    Assert-Result ((Invoke-Api GET '/api/orders/ORD-1002').Status -eq 404) 'An invalid request or quote saved an order.'
    Assert-Result ((Invoke-Api GET '/api/admin/updates').Json.revision -eq 1) 'An invalid request published an event.'

    Stop-TestServer
    Start-TestServer
    $reopened = Invoke-Api GET "/api/orders/$($order.id)"
    Assert-Result ($reopened.Status -eq 200 -and $reopened.Raw -eq $saved.Raw) 'The saved order did not survive restarting the server.'
    Write-Output "After restart, GET /api/orders/$($order.id) -> $($reopened.Status) $($reopened.Raw)"
} finally {
    Stop-TestServer
    $client.Dispose()
    foreach ($file in @($stdout, $stderr, $database, "$database-journal", "$database-wal", "$database-shm")) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
    Remove-Item -LiteralPath $testDir
}
