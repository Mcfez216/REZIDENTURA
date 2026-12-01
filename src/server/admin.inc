// admin.inc - the server's admin pages, included into rezserver.cpp (they work on its state directly).
//
// Open http://<the server's address on your own network>:7468/admin in a browser and sign in with the admin password
// (set it on the server: rezserver --set-admin-password --data <the data folder>). The pages are refused to anybody
// who comes through Cloudflare (the request says so in its headers) unless the server was started with
// --admin-remote: the world is public, its back office is not.
//
//   Dashboard     the war, who is on, counts; an announcement to the world; the line of news (MOTD)
//   Players       every account: side, city, post, career, last seen, address; search; officers played by the server
//   A player      ban (and bar his address), mute for a time, sign him out, give him a post, a new password, delete
//   Mailing list  the addresses, newest first; download as CSV; delete one; empty the list
//   Chat          the world, faction and corporation channels, newest first; take a message down (private cables
//                 between players are not shown)
//   Bans          barred addresses, banned officers
//   Log           the server's last 400 lines
//   Hall of fame  every war fought in this world

static std::string adminSalt, adminHash;
static std::map<std::string, int64_t> adminSessions;                     // token -> expiry
static std::map<std::string, std::pair<int, int64_t>> adminFails;        // address -> failed sign-ins, barred until
static std::map<std::string, std::string> adminFlash;                    // token -> the message for the next page

static void saveAdminFiles() {
    std::string b = "# address reason\n";
    for (auto& kv : bannedIps) b += net::join({kv.first, kv.second}) + "\n";
    writeAtomic(fs::path(dataDir) / "bans.tsv", b);
    std::string d = "# message ids taken down\n";
    for (int64_t id : deletedMsgs) d += std::to_string(id) + "\n";
    writeAtomic(fs::path(dataDir) / "deleted.tsv", d);
    writeAtomic(fs::path(dataDir) / "motd.txt", motd + "\n");
}
static void loadAdminFiles() {
    auto a = readTsv(fs::path(dataDir) / "admin.tsv");
    if (!a.empty() && a[0].size() >= 2) { adminSalt = a[0][0]; adminHash = a[0][1]; }
    for (auto& r : readTsv(fs::path(dataDir) / "bans.tsv")) if (!r.empty()) bannedIps[r[0]] = r.size() > 1 ? r[1] : "";
    for (auto& r : readTsv(fs::path(dataDir) / "deleted.tsv")) if (!r.empty()) deletedMsgs.insert(atoll(r[0].c_str()));
    std::ifstream m(fs::path(dataDir) / "motd.txt");
    std::string l;
    if (motd.empty() && std::getline(m, l)) { while (!l.empty() && (l.back() == '\r' || l.back() == '\n')) l.pop_back(); motd = l; }
}

static std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else if (c == '\'') o += "&#39;"; else o += c; }
    return o;
}
static std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i];
    }
    return o;
}
static std::string urlEnc(const std::string& s) {
    static const char* X = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) { if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c; else { o += '%'; o += X[c >> 4]; o += X[c & 15]; } }
    return o;
}
static std::map<std::string, std::string> parseForm(const std::string& s) {
    std::map<std::string, std::string> m;
    size_t p = 0;
    while (p <= s.size()) {
        size_t e = s.find('&', p);
        std::string kv = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
        size_t eq = kv.find('=');
        if (!kv.empty()) m[urlDecode(kv.substr(0, eq))] = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return m;
}
static std::string cookie(const std::string& head, const std::string& name) {
    size_t p = head.find("\r\nCookie:");
    if (p == std::string::npos) p = head.find("\r\ncookie:");
    if (p == std::string::npos) return "";
    size_t e = head.find("\r\n", p + 2);
    std::string line = head.substr(p + 9, e == std::string::npos ? std::string::npos : e - p - 9);
    size_t k = line.find(name + "=");
    if (k == std::string::npos) return "";
    size_t v = k + name.size() + 1, end = line.find(';', v);
    return line.substr(v, end == std::string::npos ? std::string::npos : end - v);
}
static std::string ago(int64_t t) {
    if (t <= 0) return "never";
    int64_t d = net::unixNow() - t;
    if (d < 60) return "just now";
    if (d < 3600) return std::to_string(d / 60) + " min ago";
    if (d < 86400) return std::to_string(d / 3600) + " h ago";
    return std::to_string(d / 86400) + " days ago";
}
static std::string when(int64_t t) { time_t x = (time_t)t; char b[40]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&x)); return b; }
static std::string csrfOf(const std::string& token) { return net::sha256hex("csrf|" + token).substr(0, 24); }

static std::string page(const std::string& title, const std::string& body, const std::string& token, const std::string& flash) {
    std::string h = "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>" + esc(title) + " - " + esc(worldName) + " admin</title><style>"
        "body{font:14px/1.45 system-ui,Segoe UI,sans-serif;margin:0;background:#1d1a16;color:#e9e0cb}a{color:#e0b65a}"
        "nav{background:#2a2520;padding:10px 18px;border-bottom:2px solid #7a5a2a;display:flex;gap:16px;flex-wrap:wrap;align-items:center}nav b{color:#e0b65a;margin-right:10px}"
        "main{padding:18px;max-width:1200px}table{border-collapse:collapse;width:100%;margin:10px 0}th,td{padding:5px 8px;border-bottom:1px solid #3a332a;text-align:left;vertical-align:top}"
        "th{color:#bda77a;font-weight:600;font-size:12px;text-transform:uppercase}tr:hover td{background:#26221d}"
        ".card{background:#26221d;border:1px solid #3a332a;padding:12px 16px;margin:10px 0;border-radius:4px}"
        "input,select,button{font:inherit;padding:5px 8px;background:#14120f;color:#e9e0cb;border:1px solid #5a4a30;border-radius:3px}"
        "button{background:#6e2a1e;border-color:#a8231b;cursor:pointer}button.plain{background:#2f2a24;border-color:#5a4a30}"
        ".flash{background:#30421f;border:1px solid #5f8a3a;padding:10px;margin:10px 0}.bad{color:#ff8a7a}.dim{color:#9a8f7a}.tag{font-size:11px;padding:1px 5px;border-radius:3px;background:#5a2018;margin-left:4px}"
        ".num{font-size:26px;color:#e0b65a}.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(170px,1fr));gap:10px}form.inl{display:inline}</style></head><body>";
    if (!token.empty())
        h += "<nav><b>" + esc(worldName) + " admin</b><a href='/admin'>Dashboard</a><a href='/admin/players'>Players</a><a href='/admin/mail'>Mailing list</a><a href='/admin/chat'>Chat</a>"
             "<a href='/admin/reports'>Reports" + [] { int n = 0; for (auto& r : reports) if (!r.done) n++; return n ? std::string("<span class=tag>") + std::to_string(n) + "</span>" : std::string(); }() + "</a>"
             "<a href='/admin/bans'>Bans</a><a href='/admin/email'>Email</a><a href='/admin/stats'>Statistics</a><a href='/admin/backups'>Backups</a><a href='/admin/log'>Log</a><a href='/admin/hall'>Hall of fame</a>"
             "<form class=inl method=post action='/admin/logout' style='margin-left:auto'><input type=hidden name=csrf value='" + csrfOf(token) + "'><button class=plain>Sign out</button></form></nav>";
    h += "<main>";
    if (!flash.empty()) h += "<div class=flash>" + flash + "</div>";
    return h + "<h2>" + esc(title) + "</h2>" + body + "</main></body></html>";
}
/** A form that posts one action, with the protection against forged requests. */
static std::string actForm(const std::string& token, const std::string& act, const std::string& fields, const std::string& button, const std::string& back, bool plain = false, const std::string& confirm = "") {
    return "<form class=inl method=post action='/admin/act'" + (confirm.empty() ? std::string() : " onsubmit=\"return confirm('" + esc(confirm) + "')\"") + "><input type=hidden name=csrf value='" + csrfOf(token) + "'><input type=hidden name=act value='" + act + "'>"
           "<input type=hidden name=back value='" + esc(back) + "'>" + fields + " <button" + (plain ? " class=plain" : "") + ">" + esc(button) + "</button></form>";
}
static void kick(Account& a, const std::string& why) {
    if (a.conn < 0) return;
    auto it = clients.find(a.conn);
    if (it != clients.end()) { it->second.c.send({"BYE", why}); it->second.user.clear(); }
    a.conn = -1; a.leaseUntil = net::unixNow() + leaseSecs; dirtyAcc = true;
}
static std::vector<std::vector<std::string>> mailRows() { return readTsv(fs::path(dataDir) / "mailing.tsv"); }
static void writeMail(const std::vector<std::vector<std::string>>& rows) {
    std::ofstream f(fs::path(dataDir) / "mailing.tsv", std::ios::trunc);       // in place: the file keeps its owner
    for (auto& r : rows) f << net::join(r) << "\n";
}
static void deleteAccount(const std::string& name) {
    std::string ln = lower(name);
    auto it = accounts.find(ln);
    if (it == accounts.end()) return;
    kick(it->second, "This officer no longer exists.");
    std::string real = it->second.name;
    for (auto c = corps.begin(); c != corps.end();) {
        c->second.members.erase(real); c->second.invites.erase(real);
        if (c->second.owner == real) { if (c->second.members.empty()) { c = corps.erase(c); continue; } c->second.owner = *c->second.members.begin(); }
        ++c;
    }
    events.erase(std::remove_if(events.begin(), events.end(), [&](const Event& e) { return e.to == ln; }), events.end());
    std::error_code ec;
    fs::remove(savePath(real), ec);
    fs::path bak = savePath(real); bak += ".bak"; fs::remove(bak, ec);
    desks.erase(ln); fs::remove(fs::path(dataDir) / "ci" / (ln + ".tsv"), ec);
    accounts.erase(it);
    dirtyAcc = dirtyCorp = dirtyEv = true;
    logf("admin: account " + real + " deleted");
}

static void handleHttp(Client& cl) {
    net::Conn& c = cl.c;
    std::string path = c.httpPath, query;
    if (size_t q = path.find('?'); q != std::string::npos) { query = path.substr(q + 1); path = path.substr(0, q); }
    auto Q = parseForm(query);
    if (path == "/unsubscribe") {         // public: the link at the foot of every digest
        std::string r = unsubscribe(Q["e"], Q["t"]);
        c.respond("200 OK", "text/html; charset=utf-8", "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>" + esc(worldName) + "</title><body style='font:16px system-ui;background:#1d1a16;color:#e9e0cb;padding:40px'><h2>" + esc(worldName) + "</h2><p>" + esc(r) + "</p></body>");
        return;
    }
    if (path.rfind("/admin", 0) != 0) { c.respond("200 OK", "text/plain; charset=utf-8", "Rezidentura world server. Players connect from the game.\n"); return; }
    auto html = [&](const std::string& s, const std::string& extra = "") { c.respond("200 OK", "text/html; charset=utf-8", s, extra); };
    auto redirect = [&](const std::string& to, const std::string& extra = "") { c.respond("303 See Other", "text/plain", "", "Location: " + to + "\r\n" + extra); };
    if (c.viaProxy && !adminRemote) { c.respond("403 Forbidden", "text/plain; charset=utf-8", "The admin pages are open only on the server's own network: http://<the server's local address>:" + std::to_string(port) + "/admin\n(Or start the server with --admin-remote.)\n"); return; }
    if (adminHash.empty()) { auto af = readTsv(fs::path(dataDir) / "admin.tsv"); if (!af.empty() && af[0].size() >= 2) { adminSalt = af[0][0]; adminHash = af[0][1]; } }
    if (adminHash.empty()) { html(page("Set an admin password", "<div class=card>No admin password has been set. On the server, run:<pre>sudo /opt/rezidentura/rezserver --set-admin-password --data /opt/rezidentura/data</pre>It prints a new password. Then come back here.</div>", "", "")); return; }
    int64_t now = net::unixNow();
    std::string ip = cl.ip();
    // signing in (the password is read afresh, so that --set-admin-password needs no restart)
    if (path == "/admin/login" && c.httpMethod == "POST") {
        auto af = readTsv(fs::path(dataDir) / "admin.tsv");
        if (!af.empty() && af[0].size() >= 2) { adminSalt = af[0][0]; adminHash = af[0][1]; }
        auto& f = adminFails[ip];
        if (f.second > now) { html(page("Sign in", "<p class=bad>Too many wrong passwords from this address. Try again in a few minutes.</p>", "", "")); return; }
        auto F = parseForm(c.httpBody);
        if (passHash(adminSalt, F["password"]) != adminHash) {
            if (++f.first >= 5) { f.second = now + 600; f.first = 0; }
            logf("admin: wrong password from " + ip);
            html(page("Sign in", "<p class=bad>Wrong password.</p><form method=post action='/admin/login'><input type=password name=password autofocus> <button>Sign in</button></form>", "", ""));
            return;
        }
        f = {0, 0};
        std::string token = net::randomHex(24);
        adminSessions[token] = now + 12 * 3600;
        logf("admin: signed in from " + ip);
        redirect("/admin", "Set-Cookie: rezadmin=" + token + "; Path=/admin; HttpOnly; SameSite=Strict\r\n");
        return;
    }
    std::string token = cookie(c.httpHead, "rezadmin");
    auto sit = adminSessions.find(token);
    if (token.empty() || sit == adminSessions.end() || sit->second < now) {
        html(page("Sign in", "<form method=post action='/admin/login'><input type=password name=password placeholder='admin password' autofocus> <button>Sign in</button></form>", "", ""));
        return;
    }
    sit->second = now + 12 * 3600;
    std::string flash;
    if (auto fl = adminFlash.find(token); fl != adminFlash.end()) { flash = fl->second; adminFlash.erase(fl); }
    // ---- actions
    if (c.httpMethod == "POST") {
        auto F = parseForm(c.httpBody);
        if (F["csrf"] != csrfOf(token)) { c.respond("403 Forbidden", "text/plain", "Forged request.\n"); return; }
        if (path == "/admin/logout") { adminSessions.erase(token); redirect("/admin"); return; }
        std::string act = F["act"], back = F["back"].rfind("/admin", 0) == 0 ? F["back"] : std::string("/admin");
        Account* a = acc(F["name"]);
        std::string msg;
        if (act == "ban" && a) {
            a->banned = true; a->banReason = clean(F["reason"], 200);
            kick(*a, "This officer is banned from the world" + (a->banReason.empty() ? std::string(".") : ": " + a->banReason));
            if (F["ip"] == "1" && !a->lastIp.empty()) { bannedIps[a->lastIp] = "with " + a->name + (a->banReason.empty() ? "" : ": " + a->banReason); saveAdminFiles(); }
            msg = esc(a->name) + " is banned" + (F["ip"] == "1" && !a->lastIp.empty() ? ", and his address " + esc(a->lastIp) + " is barred" : "") + ".";
        } else if (act == "unban" && a) { a->banned = false; a->banReason.clear(); msg = esc(a->name) + " is no longer banned."; }
        else if (act == "mute" && a) {
            int h = atoi(F["hours"].c_str());
            a->muteUntil = h <= 0 ? now + 100LL * 365 * 86400 : now + (int64_t)h * 3600;
            post("server", "to:" + a->name, h <= 0 ? std::string("You have been muted on the channels.") : "You have been muted on the channels for " + std::to_string(h) + " hour(s).");
            msg = esc(a->name) + (h <= 0 ? " is muted." : " is muted for " + std::to_string(h) + " hour(s).");
        } else if (act == "unmute" && a) { a->muteUntil = 0; msg = esc(a->name) + " may speak again."; }
        else if (act == "kick" && a) { kick(*a, "Signed out by the administrator."); msg = esc(a->name) + " is signed out."; }
        else if (act == "title" && a) { a->title = clean(F["title"], 32); msg = esc(a->name) + "'s post is now " + esc(a->title) + "."; }
        else if (act == "resetpw" && a) {
            std::string p = makePassword();
            a->salt = net::randomHex(16); a->hash = passHash(a->salt, p);
            kick(*a, "Your password has been changed by the administrator.");
            msg = "New password for " + esc(a->name) + ": <b style='font-size:18px;user-select:all'>" + esc(p) + "</b> - give it to him; it is not shown again.";
            logf("admin: password reset for " + a->name);
        } else if (act == "delete" && a && F["sure"] == "1") { std::string n = a->name; deleteAccount(n); msg = esc(n) + " is deleted."; back = "/admin/players"; }
        else if (act == "delete") msg = "Tick the box to confirm.";
        else if (act == "say") { std::string t = clean(F["text"], 600); if (!t.empty()) { post("server", "world", t); msg = "Announced to the world."; } }
        else if (act == "motd") { motd = clean(F["text"], 300); saveAdminFiles(); msg = "The line of news is set."; }
        else if (act == "delmsg") { deletedMsgs.insert(atoll(F["id"].c_str())); saveAdminFiles(); msg = "The message is taken down."; }
        else if (act == "undelmsg") { deletedMsgs.erase(atoll(F["id"].c_str())); saveAdminFiles(); msg = "The message is back."; }
        else if (act == "ipban") { std::string x = clean(F["ip"], 64); if (!x.empty()) { bannedIps[x] = clean(F["reason"], 200); saveAdminFiles(); msg = esc(x) + " is barred."; } }
        else if (act == "ipunban") { bannedIps.erase(F["ip"]); saveAdminFiles(); msg = esc(F["ip"]) + " is no longer barred."; }
        else if (act == "maildel") { auto rows = mailRows(); std::string e = lower(F["email"]); rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const std::vector<std::string>& r) { return r.size() > 1 && lower(r[1]) == e; }), rows.end()); writeMail(rows); msg = esc(F["email"]) + " is removed from the list."; }
        else if (act == "mailclear" && F["sure"] == "1") { writeMail({}); msg = "The mailing list is empty."; }
        else if (act == "repdone" || act == "reptake" || act == "repmute") {
            for (auto& r : reports) if (r.id == atoi(F["id"].c_str())) {
                r.done = true;
                if (act == "reptake") { deletedMsgs.insert(r.msgId); saveAdminFiles(); }
                if (act == "repmute") if (Account* m = acc(r.from)) { m->muteUntil = now + 24 * 3600; post("server", "to:" + m->name, "You have been muted on the channels for a day."); }
                msg = act == "reptake" ? "The message is taken down." : act == "repmute" ? esc(r.from) + " is muted for a day." : "Marked as dealt with.";
            }
            saveReports();
        } else if (act == "mailcfg") {
            mailCfg.url = clean(F["url"], 200); mailCfg.user = clean(F["user"], 200); if (!F["password"].empty()) mailCfg.pass = clean(F["password"], 200);
            mailCfg.from = clean(F["from"], 200); mailCfg.fromName = clean(F["fromName"], 100);
            bool wk = F["weekly"] == "1";
            if (wk && !mailCfg.weekly) lastDigest = now;              // the first one goes a week from now (or with 'Send now')
            mailCfg.weekly = wk;
            saveMail();
            msg = "Mail settings saved.";
        } else if (act == "mailtest") {
            std::string to = clean(F["to"], 120);
            msg = sendMail({to}, worldName + ": a test", "If you can read this, " + worldName + " can send e-mail.\n", false) ? "A test message is on its way to " + esc(to) + ". If it does not arrive, look at the log at the foot of the Email page." : "Fill in the server and the sender first.";
        } else if (act == "digest") {
            int n = sendDigest();
            msg = n ? "The digest is going to " + std::to_string(n) + " address(es)." : "Nothing sent: the list is empty, or mail is not set up.";
        } else if (act == "backup") msg = "Backup made: backups/" + esc(backupNow()) + ".";
        else msg = "Nothing was done.";
        if (a || act == "delete") dirtyAcc = true;
        logf("admin: " + act + (a ? " " + a->name : std::string()) + " from " + ip);
        adminFlash[token] = msg;
        redirect(back);
        return;
    }
    // ---- pages
    auto when2 = [&](const Account& a) { return a.conn >= 0 ? std::string("<b style='color:#7fd08a'>online</b>") : ago(a.lastSeen); };
    static const char* SIDE[] = {"KGB", "GRU", "Security", "Friends"};
    auto city = [](int th) { return th >= 0 && th < N_THEATRE ? std::string(THEATRES[th].city) : std::string("-"); };
    auto status = [&](const Account& a) { std::string s; if (a.banned) s += "<span class=tag>BANNED</span>"; if (a.muteUntil > now) s += "<span class=tag>MUTED</span>"; if (a.ai) s += "<span class='tag' style='background:#5a4a20'>server</span>"; return s; };
    if (path == "/admin" || path == "/admin/") {
        int humans = 0, online = 0, ai = 0, bans = 0, mutes = 0;
        for (auto& kv : accounts) { const Account& a = kv.second; if (a.ai) ai++; else humans++; if (a.conn >= 0) online++; if (a.banned) bans++; if (a.muteUntil > now) mutes++; }
        int wd = worldDay();
        float pct = 100.f * (wd - worldFromDay()) / std::max(1, worldToDay() - worldFromDay());
        std::string b = "<div class=grid>";
        auto box = [&](const std::string& n, const std::string& l) { b += "<div class=card><div class=num>" + n + "</div>" + l + "</div>"; };
        box(std::to_string(humans), "players"); box(std::to_string(online), "signed in now"); box(std::to_string(ai), "officers played by the server");
        box(std::to_string(mailRows().size()), "addresses on the mailing list"); box(std::to_string(bans), "banned"); box(std::to_string(mutes), "muted");
        b += "</div><div class=card>War " + std::to_string(era) + " - " + esc(fmtDay(wd)) + fstr(" - %.1f%% of the way to December 1991. ", pct) + "Began " + when(worldStart) + ".</div>";
        b += "<div class=card><b>Announce to the world</b> (on the world channel, from 'server')<br>" + actForm(token, "say", "<input name=text size=70 maxlength=600>", "Announce", "/admin") + "</div>";
        b += "<div class=card><b>The line of news</b> (shown on every Online screen)<br>" + actForm(token, "motd", "<input name=text size=70 maxlength=300 value='" + esc(motd) + "'>", "Set", "/admin") + "</div>";
        b += "<h3>Signed in now</h3><table><tr><th>Officer</th><th>Side</th><th>City</th><th>Address</th><th>Connection</th></tr>";
        for (auto& kv : accounts) if (kv.second.conn >= 0) b += "<tr><td><a href='/admin/player?n=" + urlEnc(kv.second.name) + "'>" + esc(kv.second.name) + "</a></td><td>" + SIDE[kv.second.faction & 3] + "</td><td>" + esc(city(kv.second.theatre)) + "</td><td>" + esc(kv.second.lastIp) + "</td><td>"
                                                               + (kv.second.lastSecure ? std::string("<span style='color:#7fd08a'>encrypted</span>") : std::string("<span class=dim>plain</span>")) + "</td></tr>";
        b += "</table>";
        html(page("Dashboard", b, token, flash));
    } else if (path == "/admin/players") {
        std::string q = lower(Q["q"]);
        bool showAi = Q["ai"] == "1";
        std::string b = "<form method=get><input name=q placeholder='name, address, corporation' value='" + esc(Q["q"]) + "'> <label><input type=checkbox name=ai value=1" + (showAi ? " checked" : "") + "> include officers played by the server</label> <button class=plain>Search</button></form>";
        b += "<table><tr><th>Officer</th><th>Side</th><th>City</th><th>Post</th><th>Corporation</th><th>Career</th><th>Last seen</th><th>Address</th><th>Joined</th></tr>";
        int n = 0;
        for (auto& kv : accounts) {
            const Account& a = kv.second;
            if (a.ai && !showAi) continue;
            if (!q.empty() && lower(a.name + " " + a.lastIp + " " + a.corp).find(q) == std::string::npos) continue;
            n++;
            b += "<tr><td><a href='/admin/player?n=" + urlEnc(a.name) + "'>" + esc(a.name) + "</a>" + status(a) + "</td><td>" + SIDE[a.faction & 3] + "</td><td>" + esc(city(a.theatre)) + "</td><td>" + esc(a.title) + "</td><td>" + esc(a.corp)
               + "</td><td>" + (a.saveVer > 0 ? esc(a.rank) + ", " + esc(fmtShort(a.day)) : std::string("<span class=dim>none</span>")) + "</td><td>" + when2(a) + "</td><td>" + esc(a.lastIp) + "</td><td>" + when(a.created).substr(0, 10) + "</td></tr>";
        }
        b += "</table><p class=dim>" + std::to_string(n) + " shown.</p>";
        html(page("Players", b, token, flash));
    } else if (path == "/admin/player") {
        Account* a = acc(Q["n"]);
        if (!a) { html(page("Not found", "<p>No such officer.</p>", token, flash)); return; }
        std::string back = "/admin/player?n=" + urlEnc(a->name), nm = "<input type=hidden name=name value='" + esc(a->name) + "'>";
        std::string b = "<div class=card><b style='font-size:18px'>" + esc(a->name) + "</b>" + status(*a) + "<br>" + SIDE[a->faction & 3] + " - " + esc(a->title) + (a->corp.empty() ? "" : " - " + esc(a->corp)) + " - " + esc(city(a->theatre))
            + "<br>Career: " + (a->saveVer > 0 ? esc(a->rank) + ", " + esc(fmtDay(a->day)) + ", version " + std::to_string(a->saveVer) : std::string("none")) + fstr(" - material this month %.0f, in all %.0f", a->monthValue, a->careerValue)
            + "<br>Joined " + when(a->created) + " - last seen " + when2(*a) + " - address " + esc(a->lastIp.empty() ? "-" : a->lastIp)
            + (a->banned ? "<br><span class=bad>Banned: " + esc(a->banReason) + "</span>" : "") + (a->muteUntil > now ? "<br><span class=bad>Muted until " + (a->muteUntil > now + 10LL * 365 * 86400 ? std::string("further notice") : when(a->muteUntil)) + "</span>" : "")
            + (a->doubledBy.empty() ? "" : "<br><span class=dim>Secretly working for " + esc(a->doubledBy) + " (the security service).</span>") + "</div>";
        b += "<div class=card><b>Ban</b><br>";
        if (a->banned) b += actForm(token, "unban", nm, "Lift the ban", back);
        else b += actForm(token, "ban", nm + "<input name=reason size=40 placeholder='reason (he is told it)'> <label><input type=checkbox name=ip value=1> also bar his address</label>", "Ban", back, false, "Ban " + a->name + "?");
        b += "</div><div class=card><b>Mute on the channels</b><br>";
        if (a->muteUntil > now) b += actForm(token, "unmute", nm, "Unmute", back);
        else b += actForm(token, "mute", nm + "<select name=hours><option value=1>1 hour</option><option value=24 selected>a day</option><option value=168>a week</option><option value=0>until further notice</option></select>", "Mute", back);
        b += "</div><div class=card><b>Other</b><br>";
        if (a->conn >= 0) b += actForm(token, "kick", nm, "Sign him out", back, true) + " ";
        b += actForm(token, "title", nm + "<input name=title size=18 value='" + esc(a->title) + "'>", "Set his post", back, true) + " ";
        if (!a->ai) b += actForm(token, "resetpw", nm, "Make a new password", back, true, "Make a new password for " + a->name + "? The old one stops working.") + " ";
        b += "</div><div class=card><b>Delete the account</b> (his career goes with it)<br>" + actForm(token, "delete", nm + "<label><input type=checkbox name=sure value=1> I am sure</label>", "Delete " + a->name, back, false, "Delete " + a->name + " for good?") + "</div>";
        b += "<h3>What he has said lately</h3><table><tr><th>When</th><th>Channel</th><th>Text</th></tr>";
        int n = 0;
        for (auto it = msgs.rbegin(); it != msgs.rend() && n < 40; ++it) if (lower(it->from) == lower(a->name) && it->channel.rfind("to:", 0) != 0) { n++; b += "<tr><td>" + when(it->time) + "</td><td>" + esc(it->channel) + "</td><td>" + esc(it->text) + "</td></tr>"; }
        b += "</table>";
        html(page(a->name, b, token, flash));
    } else if (path == "/admin/mail.csv") {
        std::string csv = "email,signed_up\r\n";
        std::set<std::string> seen;
        for (auto& r : mailRows()) if (r.size() >= 2 && seen.insert(lower(r[1])).second) csv += r[1] + "," + when(atoll(r[0].c_str())) + "\r\n";
        c.respond("200 OK", "text/csv; charset=utf-8", csv, "Content-Disposition: attachment; filename=\"mailing-list.csv\"\r\n");
    } else if (path == "/admin/mail") {
        auto rows = mailRows();
        std::string b = "<p><a href='/admin/mail.csv'>Download the list as CSV</a> (for Mailchimp, Buttondown, a spreadsheet, or the BCC line). " + std::to_string(rows.size()) + " address(es).</p><table><tr><th>Address</th><th>Signed up</th><th></th></tr>";
        for (auto it = rows.rbegin(); it != rows.rend(); ++it) if (it->size() >= 2)
            b += "<tr><td>" + esc((*it)[1]) + "</td><td>" + when(atoll((*it)[0].c_str())) + "</td><td>" + actForm(token, "maildel", "<input type=hidden name=email value='" + esc((*it)[1]) + "'>", "Remove", "/admin/mail", true) + "</td></tr>";
        b += "</table><div class=card>" + actForm(token, "mailclear", "<label><input type=checkbox name=sure value=1> I am sure</label>", "Empty the whole list", "/admin/mail", false, "Empty the mailing list?") + "</div>";
        html(page("Mailing list", b, token, flash));
    } else if (path == "/admin/chat") {
        std::string b = "<p class=dim>The world, faction and corporation channels, newest first. Private cables between players are not shown here.</p><table><tr><th>When</th><th>From</th><th>Channel</th><th>Text</th><th></th></tr>";
        int n = 0;
        for (auto it = msgs.rbegin(); it != msgs.rend() && n < 300; ++it) {
            if (it->channel.rfind("to:", 0) == 0) continue;
            n++;
            bool del = deletedMsgs.count(it->id) > 0;
            std::string chn = it->channel.rfind("faction:", 0) == 0 ? std::string("faction: ") + SIDE[atoi(it->channel.c_str() + 8) & 3] : it->channel;
            b += "<tr><td>" + when(it->time) + "</td><td>" + (acc(it->from) ? "<a href='/admin/player?n=" + urlEnc(it->from) + "'>" + esc(it->from) + "</a>" : esc(it->from)) + "</td><td>" + esc(chn) + "</td><td" + (del ? " style='text-decoration:line-through' class=dim" : "") + ">" + esc(it->text) + "</td><td>"
               + actForm(token, del ? "undelmsg" : "delmsg", "<input type=hidden name=id value='" + std::to_string(it->id) + "'>", del ? "Restore" : "Take down", "/admin/chat", true) + "</td></tr>";
        }
        html(page("Chat", b + "</table>", token, flash));
    } else if (path == "/admin/bans") {
        std::string b = "<div class=card><b>Bar an address</b> (nobody can sign in or join from it)<br>" + actForm(token, "ipban", "<input name=ip placeholder='address'> <input name=reason size=40 placeholder='reason'>", "Bar it", "/admin/bans") + "</div>";
        b += "<h3>Barred addresses</h3><table><tr><th>Address</th><th>Reason</th><th></th></tr>";
        for (auto& kv : bannedIps) b += "<tr><td>" + esc(kv.first) + "</td><td>" + esc(kv.second) + "</td><td>" + actForm(token, "ipunban", "<input type=hidden name=ip value='" + esc(kv.first) + "'>", "Lift", "/admin/bans", true) + "</td></tr>";
        b += "</table><h3>Banned officers</h3><table><tr><th>Officer</th><th>Reason</th><th>Last address</th></tr>";
        for (auto& kv : accounts) if (kv.second.banned) b += "<tr><td><a href='/admin/player?n=" + urlEnc(kv.second.name) + "'>" + esc(kv.second.name) + "</a></td><td>" + esc(kv.second.banReason) + "</td><td>" + esc(kv.second.lastIp) + "</td></tr>";
        b += "</table><h3>Muted</h3><table><tr><th>Officer</th><th>Until</th></tr>";
        for (auto& kv : accounts) if (kv.second.muteUntil > now) b += "<tr><td><a href='/admin/player?n=" + urlEnc(kv.second.name) + "'>" + esc(kv.second.name) + "</a></td><td>" + (kv.second.muteUntil > now + 10LL * 365 * 86400 ? std::string("further notice") : when(kv.second.muteUntil)) + "</td></tr>";
        html(page("Bans", b + "</table>", token, flash));
    } else if (path == "/admin/email") {
        std::string b = "<div class=card><b>Outgoing mail</b> - the account the server sends from. Most providers work: for Gmail, turn on two-step verification and make an "
                        "<i>app password</i>, then use <code>smtps://smtp.gmail.com:465</code>, your address as the user, and the app password. Outlook: <code>smtp://smtp-mail.outlook.com:587</code>.<br><br>"
                        + actForm(token, "mailcfg",
                            "<table style='width:auto'><tr><td>Server</td><td><input name=url size=40 value='" + esc(mailCfg.url) + "' placeholder='smtps://smtp.gmail.com:465'></td></tr>"
                            "<tr><td>User</td><td><input name=user size=40 value='" + esc(mailCfg.user) + "'></td></tr>"
                            "<tr><td>Password</td><td><input name=password type=password size=40 placeholder='" + (mailCfg.pass.empty() ? std::string("(none)") : std::string("(kept - type to change)")) + "'></td></tr>"
                            "<tr><td>From (address)</td><td><input name=from size=40 value='" + esc(mailCfg.from) + "'></td></tr>"
                            "<tr><td>From (name)</td><td><input name=fromName size=40 value='" + esc(mailCfg.fromName.empty() ? worldName : mailCfg.fromName) + "'></td></tr>"
                            "<tr><td></td><td><label><input type=checkbox name=weekly value=1" + (mailCfg.weekly ? " checked" : "") + "> send the weekly digest by itself, every seven days</label></td></tr></table>",
                            "Save", "/admin/email") + "</div>";
        b += "<div class=card><b>Send a test</b> " + actForm(token, "mailtest", "<input name=to size=36 placeholder='your own address'>", "Send", "/admin/email", true) + "</div>";
        b += "<div class=card><b>The weekly digest</b> - last sent " + (lastDigest ? when(lastDigest) : std::string("never")) + ". Each copy carries its own unsubscribe link. "
             + actForm(token, "digest", "", "Send it now to the mailing list", "/admin/email", false, "Send the digest to everybody on the mailing list now?") + "<pre style='white-space:pre-wrap;background:#14120f;padding:10px'>" + esc(digestText()) + "</pre></div>";
        b += "<div class=card><b>Forgotten passwords</b>: with mail set up, a player can ask for a new password from the game's sign-in page. It is sent only to the address he joined with "
             "(the server keeps a fingerprint of it, not the address). Officers who joined before this cannot use it: give them one from their page here.</div>";
        std::ifstream lf(fs::path(dataDir) / "outbox" / "mail.log");
        std::string lg((std::istreambuf_iterator<char>(lf)), std::istreambuf_iterator<char>());
        if (lg.size() > 3000) lg = lg.substr(lg.size() - 3000);
        b += "<div class=card><b>Errors from the mail server</b> (empty is good)<pre style='white-space:pre-wrap'>" + esc(lg) + "</pre></div>";
        html(page("Email", b, token, flash));
    } else if (path == "/admin/reports") {
        std::string b = "<p class=dim>Messages players have reported (right-click a line on the Online screen). Newest first.</p><table><tr><th>When</th><th>Reported by</th><th>Said by</th><th>Channel</th><th>Text</th><th>Reason</th><th></th></tr>";
        for (auto it = reports.rbegin(); it != reports.rend(); ++it) {
            const Report& r = *it;
            std::string id = "<input type=hidden name=id value='" + std::to_string(r.id) + "'>";
            b += "<tr" + std::string(r.done ? " class=dim" : "") + "><td>" + when(r.time) + "</td><td>" + esc(r.by) + "</td><td><a href='/admin/player?n=" + urlEnc(r.from) + "'>" + esc(r.from) + "</a></td><td>" + esc(r.channel.rfind("to:", 0) == 0 ? "private" : r.channel)
               + "</td><td>" + esc(r.text) + "</td><td>" + esc(r.reason) + "</td><td>" + (r.done ? std::string("dealt with") : actForm(token, "reptake", id, "Take it down", "/admin/reports") + " " + actForm(token, "repmute", id, "Mute him a day", "/admin/reports") + " " + actForm(token, "repdone", id, "Dismiss", "/admin/reports", true)) + "</td></tr>";
        }
        html(page("Reports", b + "</table>" + (reports.empty() ? "<p class=dim>Nothing has been reported.</p>" : ""), token, flash));
    } else if (path == "/admin/stats") {
        int maxSeen = 1;
        for (auto& kv : stats) maxSeen = std::max(maxSeen, (int)kv.second.seen.size());
        std::string b = "<p class=dim>Real days, newest first. Players: officers who signed in that day (not counting those played by the server).</p><table><tr><th>Day</th><th>Players</th><th></th><th>New</th><th>Most at once</th><th>Lines said</th></tr>";
        int n = 0;
        for (auto it = stats.rbegin(); it != stats.rend() && n < 90; ++it, ++n) {
            const DayStat& d = it->second;
            int w = (int)(300.0 * d.seen.size() / maxSeen);
            b += "<tr><td>" + esc(d.date) + "</td><td>" + std::to_string(d.seen.size()) + "</td><td><div style='background:#a8231b;height:10px;width:" + std::to_string(w) + "px'></div></td><td>" + std::to_string(d.joined) + "</td><td>" + std::to_string(d.peak) + "</td><td>" + std::to_string(d.said) + "</td></tr>";
        }
        // who keeps coming back: of those who joined in a week, how many were seen a week later
        int joined = 0, back = 0;
        for (auto& kv : accounts) if (!kv.second.ai && kv.second.created < now - 7 * 86400) { joined++; if (kv.second.lastSeen > kv.second.created + 7 * 86400) back++; }
        b += "</table><div class=card>Of " + std::to_string(joined) + " player(s) who joined more than a week ago, " + std::to_string(back) + " came back after their first week" + (joined ? fstr(" (%d%%)", 100 * back / joined) : std::string()) + ".</div>";
        int sides[4] = {0, 0, 0, 0}, cities[N_THEATRE] = {};
        for (auto& kv : accounts) if (!kv.second.ai) { sides[kv.second.faction & 3]++; if (kv.second.home >= 0 && kv.second.home < N_THEATRE) cities[kv.second.home]++; }
        b += "<div class=card><b>Sides:</b> KGB " + std::to_string(sides[0]) + ", GRU " + std::to_string(sides[1]) + ", security service " + std::to_string(sides[2]) + ". <b>First cities:</b>";
        for (int c2 : CITIES) b += " " + esc(THEATRES[c2].city) + " " + std::to_string(cities[c2]) + ";";
        html(page("Statistics", b + "</div>", token, flash));
    } else if (path == "/admin/backups") {
        std::string b = "<div class=card>A copy of the whole data folder is made once a day, in <code>" + esc((fs::path(dataDir) / "backups").string()) + "</code>; the newest 14 are kept. Last: " + (lastBackup ? when(lastBackup) : std::string("never")) + ". "
                        + actForm(token, "backup", "", "Back up now", "/admin/backups") + "</div><table><tr><th>Backup</th><th>Size</th></tr>";
        std::error_code ec;
        std::vector<fs::path> all;
        for (auto& e : fs::directory_iterator(fs::path(dataDir) / "backups", ec)) if (e.is_directory()) all.push_back(e.path());
        std::sort(all.rbegin(), all.rend());
        for (auto& pth : all) {
            uintmax_t sz = 0;
            for (auto& f : fs::recursive_directory_iterator(pth, ec)) if (f.is_regular_file()) sz += f.file_size();
            b += "<tr><td>" + esc(pth.filename().string()) + "</td><td>" + fstr("%.1f MB", sz / 1048576.0) + "</td></tr>";
        }
        b += "</table><div class=card><b>To restore one:</b> stop the server (<code>sudo systemctl stop rezserver</code>), copy the backup's contents over the data folder "
             "(<code>sudo cp -a /opt/rezidentura/data/backups/NAME/. /opt/rezidentura/data/</code>), and start it again (<code>sudo systemctl start rezserver</code>).</div>";
        html(page("Backups", b, token, flash));
    } else if (path == "/admin/log") {
        std::string b = "<pre style='white-space:pre-wrap'>";
        for (auto it = logRing.rbegin(); it != logRing.rend(); ++it) b += esc(*it) + "\n";
        html(page("Log", b + "</pre>", token, flash));
    } else if (path == "/admin/hall") {
        std::string b = "<table><tr><th>War</th><th>From</th><th>To</th><th>Won by</th><th>Scores</th><th>Remembered</th><th>The service's best</th></tr>";
        for (auto& h : hall) if (h.size() >= 6) b += "<tr><td>" + esc(h[0]) + "</td><td>" + when(atoll(h[1].c_str())).substr(0, 10) + "</td><td>" + when(atoll(h[2].c_str())).substr(0, 10) + "</td><td>" + esc(h[3]) + "</td><td>" + esc(h[4]) + "</td><td>" + esc(h[5]) + "</td><td>" + esc(h.size() > 6 ? h[6] : "") + "</td></tr>";
        html(page("Hall of fame", b + "</table>" + (hall.empty() ? "<p class=dim>No war has ended yet.</p>" : ""), token, flash));
    } else c.respond("404 Not Found", "text/plain", "Not found.\n");
}
