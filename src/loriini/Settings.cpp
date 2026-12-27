#include "loriini/Settings.h"

#include <Preferences.h>
#include <ArduinoLog.h>
#include "loriini/Configuration.h"

String HTML_escape(const char *text) {
  String out;
  if (!text) return out;
  out.reserve(strlen(text) + 8);
  for (const char *p = text; *p; p++) {
    switch (*p) {
      case '&':  out += "&amp;"; break;
      case '<':  out += "&lt;"; break;
      case '>':  out += "&gt;"; break;
      case '"':  out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default:   out += *p; break;
    }
  }
  return out;
}

// A whole number typed into a form field; anything else is passed on as text for fromJson() to reject
static void numberToJson(const char *key, const String &arg, JsonObject json) {
  String a = arg;
  a.trim();
  if (!a.length()) return;
  bool numeric = true;
  for (unsigned i = 0; i < a.length(); i++) {
    if (!isDigit(a[i]) && !(i == 0 && a[i] == '-' && a.length() > 1)) {
      numeric = false;
      break;
    }
  }
  if (numeric) {
    json[key] = a.toInt();
  } else {
    json[key] = a;
  }
}

// --- CSetting

bool CSetting::isOnPage(const char *path) const {
  return web && (page && path ? !strcmp(page, path) : page == path);
}

void CSetting::formToJson(bool present, const String &arg, JsonObject json) const {
  if (!present) return;
  if (isSecret && !arg.length()) return;  // A secret left blank on the form stays as it is
  json[key] = arg;
}

void CSetting::printHelp(Print &out, const char *prefix) const {
  if (!help && !(prefix && *prefix)) return;
  out.print("<sub><small>");
  if (prefix) out.print(prefix);
  if (prefix && *prefix && help) out.print(" - ");
  if (help) out.print(HTML_escape(help));
  out.print("</small></sub>");
}

// --- CTextSetting

CTextSetting::CTextSetting(const char *key, const char *label, char *value, size_t size, const char *def,
    const char *help, size_t minLength, check_fn check)
: CSetting(key, label, help), value(value), size(size), def(def ? def : ""), minLength(minLength), check(check) {
}

bool CTextSetting::valid(const char *v, String &error) const {
  size_t len = strlen(v);
  if (len >= size) {
    error = "at most " + String(size - 1) + " characters";
    return false;
  }
  if (len < minLength) {
    error = minLength == 1 ? String("can't be blank") : "at least " + String(minLength) + " characters";
    return false;
  }
  return !check || check(v, error);
}

void CTextSetting::setDefault() {
  strlcpy(value, def, size);
}

void CTextSetting::load(Preferences &prefs) {
  String error;
  if (prefs.isKey(nvsKey)) {
    String v = prefs.getString(nvsKey);
    if (valid(v.c_str(), error)) {
      strlcpy(value, v.c_str(), size);
      return;
    }
    Log.warningln("Setting %s: stored value invalid (%s), using the default", key, error.c_str());
  }
  setDefault();
}

void CTextSetting::save(Preferences &prefs) const {
  prefs.putString(nvsKey, value);
}

void CTextSetting::toJson(JsonObject json) const {
  json[key] = value;
}

bool CTextSetting::fromJson(JsonVariantConst v, String &error) {
  if (!v.is<const char*>()) {
    error = "must be text";
    return false;
  }
  const char *s = v.as<const char*>();
  if (!valid(s, error)) return false;
  strlcpy(value, s, size);
  return true;
}

void CTextSetting::printField(Print &out) const {
  out.printf("<label>%s<input type='%s' name='%s' value='%s' maxlength='%u'",
    HTML_escape(label).c_str(), isSecret ? "password" : "text", key,
    isSecret ? "" : HTML_escape(value).c_str(), (unsigned)(size - 1));
  if (minLength) out.printf(" minlength='%u' required", (unsigned)minLength);
  if (isSecret) out.print(" placeholder='(unchanged)' autocomplete='off'");
  out.print(">");
  printHelp(out);
  out.print("</label>\n");
}

// --- CIntSetting

CIntSetting::CIntSetting(const char *key, const char *label, std::function<long()> get, std::function<void(long)> set,
    long min, long max, long def, const char *help)
: CSetting(key, label, help), get(get), set(set), min(min), max(max), def(def) {
}

void CIntSetting::load(Preferences &prefs) {
  if (prefs.isKey(nvsKey)) {
    long v = prefs.getInt(nvsKey, def);
    if (v >= min && v <= max) {
      set(v);
      return;
    }
    Log.warningln("Setting %s: stored value %l out of range, using the default", key, v);
  }
  setDefault();
}

void CIntSetting::save(Preferences &prefs) const {
  prefs.putInt(nvsKey, get());
}

void CIntSetting::toJson(JsonObject json) const {
  json[key] = get();
}

bool CIntSetting::fromJson(JsonVariantConst v, String &error) {
  if (!v.is<long>()) {
    error = "must be a whole number";
    return false;
  }
  long n = v.as<long>();
  if (n < min || n > max) {
    error = "must be " + String(min) + " to " + String(max);
    return false;
  }
  set(n);
  return true;
}

void CIntSetting::formToJson(bool present, const String &arg, JsonObject json) const {
  if (present) numberToJson(key, arg, json);
}

void CIntSetting::printField(Print &out) const {
  const long v = get();
  if (isSlider) {
    out.printf("<label>%s<input type='range' name='%s' min='%ld' max='%ld' value='%ld' "
      "oninput='document.getElementById(\"%s_value\").textContent = this.value'>",
      HTML_escape(label).c_str(), key, min, max, v, key);
    String prefix = "<span id='" + String(key) + "_value'>" + String(v) + "</span>" + HTML_escape(unit);
    printHelp(out, prefix.c_str());
  } else {
    out.printf("<label>%s<input type='number' name='%s' min='%ld' max='%ld' value='%ld'>",
      HTML_escape(label).c_str(), key, min, max, v);
    printHelp(out, HTML_escape(unit).c_str());
  }
  out.print("</label>\n");
}

// --- CBoolSetting

CBoolSetting::CBoolSetting(const char *key, const char *label, bool *value, bool def, const char *help)
: CSetting(key, label, help), value(value), def(def) {
}

void CBoolSetting::load(Preferences &prefs) {
  *value = prefs.isKey(nvsKey) ? prefs.getBool(nvsKey, def) : def;
}

void CBoolSetting::save(Preferences &prefs) const {
  prefs.putBool(nvsKey, *value);
}

void CBoolSetting::toJson(JsonObject json) const {
  json[key] = *value;
}

bool CBoolSetting::fromJson(JsonVariantConst v, String &error) {
  if (!v.is<bool>()) {
    error = "must be true or false";
    return false;
  }
  *value = v.as<bool>();
  return true;
}

void CBoolSetting::formToJson(bool present, const String &arg, JsonObject json) const {
  json[key] = present;  // Browsers only send checked boxes
}

void CBoolSetting::printField(Print &out) const {
  out.printf("<label><input type='checkbox' role='switch' name='%s' value='1'%s> %s</label>",
    key, *value ? " checked" : "", HTML_escape(label).c_str());
  if (help) {
    out.printf("<small>%s</small>", HTML_escape(help).c_str());
  }
  out.print("\n");
}

// --- CChoiceSetting

CChoiceSetting::CChoiceSetting(const char *key, const char *label, std::function<long()> get,
    std::function<void(long)> set, choices_fn choices, long def, const char *help, valid_fn valid)
: CSetting(key, label, help), get(get), set(set), choices(choices), def(def), validFn(valid) {
}

bool CChoiceSetting::valid(long v) const {
  if (validFn) return validFn(v);
  long c;
  String l;
  for (uint8_t i = 0; choices(i, c, l); i++) {
    if (c == v) return true;
  }
  return false;
}

void CChoiceSetting::load(Preferences &prefs) {
  if (prefs.isKey(nvsKey)) {
    long v = prefs.getInt(nvsKey, def);
    if (valid(v)) {
      set(v);
      return;
    }
    Log.warningln("Setting %s: stored value %l not allowed, using the default", key, v);
  }
  setDefault();
}

void CChoiceSetting::save(Preferences &prefs) const {
  prefs.putInt(nvsKey, get());
}

void CChoiceSetting::toJson(JsonObject json) const {
  json[key] = get();
}

bool CChoiceSetting::fromJson(JsonVariantConst v, String &error) {
  if (!v.is<long>()) {
    error = "must be a whole number";
    return false;
  }
  long n = v.as<long>();
  if (!valid(n)) {
    error = String(n) + " isn't allowed";
    return false;
  }
  set(n);
  return true;
}

void CChoiceSetting::formToJson(bool present, const String &arg, JsonObject json) const {
  if (present) numberToJson(key, arg, json);
}

void CChoiceSetting::printField(Print &out) const {
  const long current = get();
  out.printf("<label>%s<select name='%s'>", HTML_escape(label).c_str(), key);
  bool listed = false;
  long v;
  String l;
  for (uint8_t i = 0; choices(i, v, l); i++) {
    listed |= v == current;
    out.printf("<option value='%ld'%s>%s</option>", v, v == current ? " selected" : "", HTML_escape(l.c_str()).c_str());
  }
  if (!listed) {
    // Imported or set some other way: keep it selectable
    out.printf("<option value='%ld' selected>%ld</option>", current, current);
  }
  out.print("</select>");
  printHelp(out);
  out.print("</label>\n");
}

// --- CSettings

static bool settingsLoaded = false;

CSetting& CSettings::add(CSetting *setting) {
  static std::vector<CSetting*> rejected;   // Owned, never used
  const char *key = setting->key;
  bool ok = key && *key && key[0] != '_';
  char nvsKey[16];
  strlcpy(nvsKey, key ? key : "", sizeof(nvsKey));
  for (CSetting *s : settings) {
    if (!ok) break;
    if (!strcmp(s->key, key) || !strcmp(s->nvsKey, nvsKey)) {
      ok = false;
    }
  }
  if (!ok) {
    Log.errorln("Setting '%s': key empty, reserved or not unique (in its first 15 characters) - ignored", key ? key : "");
    rejected.push_back(setting);
    return *setting;
  }
  strlcpy(setting->nvsKey, nvsKey, sizeof(setting->nvsKey));
  setting->group = currentGroup;
  setting->page = currentPage;
  settings.push_back(setting);

  if (settingsLoaded) {
    // Registered after Loriini.begin(): load it now
    Log.warningln("Setting '%s' added after the settings were loaded", key);
    Preferences prefs;
    prefs.begin(LORIINI_SETTINGS_NAMESPACE, false);
    setting->load(prefs);
    prefs.end();
  }
  return *setting;
}

CSetting* CSettings::find(const char *key) const {
  for (CSetting *s : settings) {
    if (!strcmp(s->key, key)) return s;
  }
  return nullptr;
}

void CSettings::load() {
  Preferences prefs;
  if (!prefs.begin(LORIINI_SETTINGS_NAMESPACE, false)) {
    Log.errorln("Settings: can't open NVS namespace '%s', using defaults", LORIINI_SETTINGS_NAMESPACE);
    for (CSetting *s : settings) s->setDefault();
  } else {
    for (CSetting *s : settings) s->load(prefs);
    prefs.end();
  }
  settingsLoaded = true;
  Log.noticeln("Settings: %i loaded from '%s'", settings.size(), LORIINI_SETTINGS_NAMESPACE);
}

void CSettings::save() {
  Preferences prefs;
  if (!prefs.begin(LORIINI_SETTINGS_NAMESPACE, false)) {
    Log.errorln("Settings: can't open NVS namespace '%s', not saved", LORIINI_SETTINGS_NAMESPACE);
    return;
  }
  for (CSetting *s : settings) s->save(prefs);
  prefs.end();
  Log.infoln("Settings saved");
}

void CSettings::wipe() {
  Preferences prefs;
  if (prefs.begin(LORIINI_SETTINGS_NAMESPACE, false)) {
    prefs.clear();
    prefs.end();
  }
  Log.warningln("Settings wiped");
}

uint8_t CSettings::getByte(const char *nvsKey, uint8_t def) {
  Preferences prefs;
  if (!prefs.begin(LORIINI_SETTINGS_NAMESPACE, false)) return def;
  uint8_t v = prefs.isKey(nvsKey) ? prefs.getUChar(nvsKey, def) : def;
  prefs.end();
  return v;
}

void CSettings::putByte(const char *nvsKey, uint8_t value) {
  Preferences prefs;
  if (!prefs.begin(LORIINI_SETTINGS_NAMESPACE, false)) return;
  prefs.putUChar(nvsKey, value);
  prefs.end();
}

void CSettings::toJson(JsonObject json) const {
  for (CSetting *s : settings) {
    if (s->exported) s->toJson(json);
  }
}

bool CSettings::fromJson(JsonObjectConst json, String &error) {
  // Everything as it is now (secrets too), to put back if any value is rejected
  JsonDocument backup;
  JsonObject before = backup.to<JsonObject>();
  for (CSetting *s : settings) s->toJson(before);

  for (CSetting *s : settings) {
    JsonVariantConst v = json[s->key];
    if (v.isNull()) continue;
    String why;
    if (!s->fromJson(v, why)) {
      error = String(s->key) + " " + why;
      for (CSetting *r : settings) {
        String ignored;
        r->fromJson(before[r->key], ignored);
      }
      return false;
    }
  }
  return true;
}

bool CSettings::hasPage(const char *page) const {
  for (CSetting *s : settings) {
    if (s->isOnPage(page)) return true;
  }
  return false;
}

void CSettings::printForm(Print &out, const char *page) const {
  bool open = false;
  const char *group = nullptr;
  for (CSetting *s : settings) {
    if (!s->isOnPage(page)) continue;
    if (!open || s->group != group) {
      if (open) out.print("</fieldset>\n");
      out.print("<fieldset>\n");
      if (s->group) out.printf("<legend><strong>%s</strong></legend>\n", HTML_escape(s->group).c_str());
      open = true;
      group = s->group;
    }
    s->printField(out);
  }
  if (open) out.print("</fieldset>\n");
}
