// mail.inc - e-mail from the server, included into rezserver.cpp: the weekly digest to the mailing list, and a new
// password for a player who has forgotten his. The server does not speak SMTP itself: it writes the message to a file
// and hands it to curl (on Ubuntu as standard; on Windows 10 and later as curl.exe), with the account you give it in
// data/smtp.conf - set on the admin pages (Email). Any provider that offers SMTP works: Gmail with an app password,
// Outlook, Zoho, Brevo, Mailgun, your own domain's mail.

struct MailCfg { std::string url, user, pass, from, fromName; bool weekly = false; };
static MailCfg mailCfg;
static int64_t lastDigest = 0;
static std::string mailSecret;                              // signs the unsubscribe links

static void loadMail() {
    std::ifstream f(fs::path(dataDir) / "smtp.conf");
    std::string l;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        size_t eq = l.find('=');
        if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "url") mailCfg.url = v; else if (k == "user") mailCfg.user = v; else if (k == "password") mailCfg.pass = v;
        else if (k == "from") mailCfg.from = v; else if (k == "fromName") mailCfg.fromName = v; else if (k == "weekly") mailCfg.weekly = v == "1";
        else if (k == "lastDigest") lastDigest = atoll(v.c_str());
    }
    auto sec = readTsv(fs::path(dataDir) / "secret.tsv");
    if (!sec.empty() && !sec[0].empty()) mailSecret = sec[0][0];
    if (mailSecret.empty()) { mailSecret = net::randomHex(32); writeAtomic(fs::path(dataDir) / "secret.tsv", "# signs unsubscribe links; keep it\n" + mailSecret + "\n"); }
}
static void saveMail() {
    std::string s = "# the server's outgoing mail (set on the admin pages). The password is kept here in clear: use an app password made for this.\n";
    s += "url=" + mailCfg.url + "\nuser=" + mailCfg.user + "\npassword=" + mailCfg.pass + "\nfrom=" + mailCfg.from + "\nfromName=" + mailCfg.fromName + "\nweekly=" + (mailCfg.weekly ? "1" : "0") + "\nlastDigest=" + std::to_string(lastDigest) + "\n";
    writeAtomic(fs::path(dataDir) / "smtp.conf", s);
#ifndef _WIN32
    chmod((fs::path(dataDir) / "smtp.conf").string().c_str(), 0600);
#endif
}
static bool mailReady() { return !mailCfg.url.empty() && !mailCfg.from.empty(); }
static std::string unsubToken(const std::string& email) { return net::sha256hex(mailSecret + "|unsub|" + lower(email)).substr(0, 20); }
static std::string unsubLink(const std::string& email) { return std::string("https://") + WORLD_HOST + "/unsubscribe?e=" + email + "&t=" + unsubToken(email); }

/**
 * Sends one message, to one address or (bcc) to many: written to a file and given to curl, in the background.
 * Returns false if mail is not set up.
 */
static bool sendMail(const std::vector<std::string>& to, const std::string& subject, const std::string& body, bool bcc) {
    if (!mailReady() || to.empty()) return false;
    fs::path dir = fs::path(dataDir) / "outbox";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string id = net::randomHex(8);
    time_t t = (time_t)net::unixNow();
    char date[64];
    strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S +0000", gmtime(&t));
    std::string msg = "From: " + (mailCfg.fromName.empty() ? std::string() : "\"" + mailCfg.fromName + "\" ") + "<" + mailCfg.from + ">\r\n"
                    + "To: " + (bcc ? std::string("undisclosed-recipients:;") : to[0]) + "\r\nSubject: " + subject + "\r\nDate: " + date + "\r\n"
                    + "Message-ID: <" + id + "@" + WORLD_HOST + ">\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: 8bit\r\n\r\n";
    std::string b = body;
    for (size_t p = 0; (p = b.find('\n', p)) != std::string::npos; p += 2) if (p == 0 || b[p - 1] != '\r') { b.insert(p, "\r"); }
    msg += b + "\r\n";
    fs::path mf = dir / (id + ".eml"), cf = dir / (id + ".cfg");
    { std::ofstream f(mf, std::ios::binary); f << msg; }
    {   // the account goes in a config file, not on the command line where any user of the machine could read it
        std::ofstream f(cf, std::ios::binary);
        auto q = [](const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o + "\""; };
        f << "url = " << q(mailCfg.url) << "\n";
        if (!mailCfg.user.empty()) f << "user = " << q(mailCfg.user + ":" + mailCfg.pass) << "\n";
        f << "mail-from = " << q(mailCfg.from) << "\n";
        for (auto& r : to) f << "mail-rcpt = " << q(r) << "\n";
        f << "upload-file = " << q(mf.string()) << "\nsilent\nshow-error\nmax-time = 120\n";
        bool local = mailCfg.url.find("://127.0.0.1") != std::string::npos || mailCfg.url.find("://localhost") != std::string::npos;
        if (!local) f << "ssl-reqd\n";                     // never in clear over the internet (a relay on this machine is the exception)
    }
#ifndef _WIN32
    chmod(cf.string().c_str(), 0600);
    std::string cmd = "(curl -K '" + cf.string() + "' >> '" + (dir / "mail.log").string() + "' 2>&1; rm -f '" + cf.string() + "' '" + mf.string() + "') &";
#else
    std::string cmd = "start \"\" /b cmd /c \"curl -K \"" + cf.string() + "\" >> \"" + (dir / "mail.log").string() + "\" 2>&1 & del \"" + cf.string() + "\" \"" + mf.string() + "\"\"";
#endif
    if (system(cmd.c_str()) != 0) {}
    logf("mail: \"" + subject + "\" to " + (to.size() == 1 ? to[0] : std::to_string(to.size()) + " addresses"));
    return true;
}

/** The week in the world, for the mailing list. */
static std::string digestText() {
    int64_t now = net::unixNow();
    int wd = worldDay();
    std::string s = worldName + " - the week in the world\n\n";
    s += "It is " + fmtDay(wd) + fstr(" in war %d (%.0f%% of the way from 1955 to 1991).\n\n", era, 100.f * (wd - worldFromDay()) / std::max(1, worldToDay() - worldFromDay()));
    std::string news;
    for (auto it = gazette.rbegin(); it != gazette.rend(); ++it) if (it->faction == -1 && now - it->time < 7 * 86400) news += "  - " + it->text + "\n";
    for (auto it = msgs.rbegin(); it != msgs.rend(); ++it) if (it->from == "server" && it->channel == "world" && now - it->time < 7 * 86400 && !deletedMsgs.count(it->id)) news += "  - " + it->text + "\n";
    s += news.empty() ? "A quiet week in the papers.\n" : "IN THE NEWS\n" + news;
    int joined = 0, on = 0;
    for (auto& kv : accounts) if (!kv.second.ai) { if (now - kv.second.created < 7 * 86400) joined++; if (now - kv.second.lastSeen < 7 * 86400) on++; }
    s += fstr("\n%d officer(s) were in the world this week; %d joined.\n", on, joined);
    std::vector<const Account*> best;
    for (auto& kv : accounts) if (!kv.second.ai && isOfficer(kv.second) && kv.second.monthValue > 0) best.push_back(&kv.second);
    std::sort(best.begin(), best.end(), [](const Account* x, const Account* y) { return x->monthValue > y->monthValue; });
    if (!best.empty()) {
        s += "\nTHE HONOUR BOARD (this month)\n";
        for (size_t i = 0; i < best.size() && i < 5; i++) s += "  " + std::to_string(i + 1) + ". " + best[i]->name + fstr(" - %.0f", best[i]->monthValue) + "\n";
    }
    s += fstr("\nTHE WAR SO FAR: KGB %.0f, GRU %.0f, security service %.0f, Stasi %.0f.\n", eraScore[0], eraScore[1], eraScore[2], eraScore[3]);
    if (!motd.empty()) s += "\n" + motd + "\n";
    return s;
}
static int sendDigest() {
    std::set<std::string> seen;
    std::vector<std::string> list;
    for (auto& r : readTsv(fs::path(dataDir) / "mailing.tsv")) if (r.size() >= 2 && seen.insert(lower(r[1])).second) list.push_back(r[1]);
    if (list.empty() || !mailReady()) return 0;
    std::string body = digestText();
    // one message each: every one carries its own unsubscribe link
    for (auto& e : list) sendMail({e}, worldName + ": the week in the world", body + "\n--\nYou signed up for news of " + worldName + " when you joined. To stop it: " + unsubLink(e) + "\n", false);
    lastDigest = net::unixNow();
    saveMail();
    return (int)list.size();
}
/** The public page an unsubscribe link opens. */
static std::string unsubscribe(const std::string& email, const std::string& token) {
    if (email.empty() || token != unsubToken(email)) return "That link is not valid.";
    auto rows = readTsv(fs::path(dataDir) / "mailing.tsv");
    size_t before = rows.size();
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const std::vector<std::string>& r) { return r.size() > 1 && lower(r[1]) == lower(email); }), rows.end());
    std::ofstream f(fs::path(dataDir) / "mailing.tsv", std::ios::trunc);
    for (auto& r : rows) f << net::join(r) << "\n";
    logf("mail: unsubscribed (" + std::to_string(before - rows.size()) + ")");
    return "You will not hear from " + worldName + " again. (Your officer is not affected.)";
}
