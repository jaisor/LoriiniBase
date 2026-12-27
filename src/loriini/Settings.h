#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <vector>

class Preferences;

// Persisted settings, the base's and a gadget's alike. Each setting points at the variable that holds
// its value in RAM (the base's are in `configuration`, a gadget's wherever it likes) and takes care of
// the rest: the default, validation, storage in NVS, the /config JSON export and import (under the same
// key) and its field on the Device web page, or on a page of the gadget's own (CModule::webPages()).
//
// A gadget registers its settings before Loriini.begin(), which loads them all:
//   CSettings &s = Loriini.settings();
//   s.group("Sensors");                                       // a new fieldset on the Device page
//   s.addInt("sampleSec", "Sample interval", &sampleSec, 5, 3600, 60, "Seconds between readings");
//   s.addBool("fahrenheit", "Fahrenheit", &fahrenheit, false);
// Values are applied to the variables as they're imported or saved on the web page (from the web
// server's task); a gadget reads them where it needs them, the way the display polls brightness.
// CONFIG_save() writes them all, e.g. after the gadget changed one from the device's own UI.
//
// Keys: unique, letters and digits, not starting with '_'. Up to 15 characters are best, as only
// the first 15 make the NVS key (they must be unique too).

class CSetting {

public:
  CSetting(const char *key, const char *label, const char *help) : key(key), label(label), help(help) {}
  virtual ~CSetting() {}

  const char * const key;     // JSON name and web form field
  const char * const label;   // Web page
  const char * const help;    // Hint under the field on the web page, or nullptr

  // Not on any page's settings form (it's set elsewhere, like the WiFi network on the WiFi page)
  CSetting& hidden() { web = false; return *this; }
  // Imported but never exported (e.g. a password); shown, if at all, without its value
  CSetting& secret() { exported = false; isSecret = true; return *this; }

  bool isWeb() const { return web; }
  bool isExported() const { return exported; }
  const char* getGroup() const { return group; }
  // The module's web page it's on (CSettings::page()), or nullptr for the Device page
  const char* getPage() const { return page; }
  bool isOnPage(const char *path) const;   // Has a field on that page; nullptr = the Device page

  virtual void setDefault() = 0;
  virtual void load(Preferences &prefs) = 0;          // Missing or invalid: the default
  virtual void save(Preferences &prefs) const = 0;
  virtual void toJson(JsonObject json) const = 0;
  // Validates and applies; leaves the value as it was and explains why if it's not valid
  virtual bool fromJson(JsonVariantConst value, String &error) = 0;
  // A form field as posted (present = the field was in the request) into the JSON fromJson() takes
  virtual void formToJson(bool present, const String &arg, JsonObject json) const;
  virtual void printField(Print &out) const = 0;      // Label and input, for the web page

protected:
  bool isSecret = false;
  char nvsKey[16] = "";

  void printHelp(Print &out, const char *prefix = nullptr) const;

private:
  friend class CSettings;
  const char *group = nullptr;
  const char *page = nullptr;
  bool web = true;
  bool exported = true;
};

// Text up to size - 1 characters, at least minLength
class CTextSetting : public CSetting {

public:
  using check_fn = std::function<bool(const char *value, String &error)>;

  CTextSetting(const char *key, const char *label, char *value, size_t size, const char *def, const char *help,
    size_t minLength, check_fn check = nullptr);

  void setDefault() override;
  void load(Preferences &prefs) override;
  void save(Preferences &prefs) const override;
  void toJson(JsonObject json) const override;
  bool fromJson(JsonVariantConst value, String &error) override;
  void printField(Print &out) const override;

private:
  char *value;
  size_t size;
  const char *def;
  size_t minLength;
  check_fn check;

  bool valid(const char *v, String &error) const;
};

// Whole number in [min, max], any integer type
class CIntSetting : public CSetting {

public:
  CIntSetting(const char *key, const char *label, std::function<long()> get, std::function<void(long)> set,
    long min, long max, long def, const char *help);

  // A slider instead of a number field, with the value and its unit (e.g. "%") under it
  CIntSetting& slider(const char *unit = "") { isSlider = true; this->unit = unit; return *this; }
  CIntSetting& unitLabel(const char *unit) { this->unit = unit; return *this; }

  void setDefault() override { set(def); }
  void load(Preferences &prefs) override;
  void save(Preferences &prefs) const override;
  void toJson(JsonObject json) const override;
  bool fromJson(JsonVariantConst value, String &error) override;
  void formToJson(bool present, const String &arg, JsonObject json) const override;
  void printField(Print &out) const override;

private:
  std::function<long()> get;
  std::function<void(long)> set;
  long min, max, def;
  bool isSlider = false;
  const char *unit = "";
};

class CBoolSetting : public CSetting {

public:
  CBoolSetting(const char *key, const char *label, bool *value, bool def, const char *help);

  void setDefault() override { *value = def; }
  void load(Preferences &prefs) override;
  void save(Preferences &prefs) const override;
  void toJson(JsonObject json) const override;
  bool fromJson(JsonVariantConst value, String &error) override;
  void formToJson(bool present, const String &arg, JsonObject json) const override;  // Unchecked = absent
  void printField(Print &out) const override;

private:
  bool *value;
  bool def;
};

// One of a list of values, shown as a drop-down. The list comes from a function, so it can be built
// from a table or formatted on the fly: choices(i, value, label) fills in entry i and returns false
// past the last one. valid decides what an import may set; without it, only the listed values.
class CChoiceSetting : public CSetting {

public:
  using choices_fn = std::function<bool(uint8_t index, long &value, String &label)>;
  using valid_fn = std::function<bool(long value)>;

  CChoiceSetting(const char *key, const char *label, std::function<long()> get, std::function<void(long)> set,
    choices_fn choices, long def, const char *help, valid_fn valid = nullptr);

  void setDefault() override { set(def); }
  void load(Preferences &prefs) override;
  void save(Preferences &prefs) const override;
  void toJson(JsonObject json) const override;
  bool fromJson(JsonVariantConst value, String &error) override;
  void formToJson(bool present, const String &arg, JsonObject json) const override;
  void printField(Print &out) const override;

private:
  std::function<long()> get;
  std::function<void(long)> set;
  choices_fn choices;
  long def;
  valid_fn validFn;

  bool valid(long v) const;
};

// A static table of choices, for CSettings::addChoice()
struct setting_choice_t {
  long value;
  const char *label;
};

class CSettings {

public:
  // Settings added from now on go in a fieldset with this legend
  void group(const char *legend) { currentGroup = legend; }
  // Settings added from now on go on this page of the module's (web_page_t::path, Module.h) instead of
  // the Device page (nullptr), without a group until the next group(). Every module starts on the Device page.
  void page(const char *path) { currentPage = path; currentGroup = nullptr; }
  const char* getPage() const { return currentPage; }

  CSetting& add(CSetting *setting);   // Owned

  CTextSetting& addText(const char *key, const char *label, char *value, size_t size, const char *def,
      const char *help = nullptr, size_t minLength = 0, CTextSetting::check_fn check = nullptr) {
    return static_cast<CTextSetting&>(add(new CTextSetting(key, label, value, size, def, help, minLength, check)));
  }

  template<typename T>
  CIntSetting& addInt(const char *key, const char *label, T *value, long min, long max, long def,
      const char *help = nullptr) {
    return static_cast<CIntSetting&>(add(new CIntSetting(key, label,
      [value]() { return (long)*value; }, [value](long v) { *value = (T)v; }, min, max, def, help)));
  }

  CBoolSetting& addBool(const char *key, const char *label, bool *value, bool def, const char *help = nullptr) {
    return static_cast<CBoolSetting&>(add(new CBoolSetting(key, label, value, def, help)));
  }

  template<typename T>
  CChoiceSetting& addChoice(const char *key, const char *label, T *value, CChoiceSetting::choices_fn choices,
      long def, const char *help = nullptr, CChoiceSetting::valid_fn valid = nullptr) {
    return static_cast<CChoiceSetting&>(add(new CChoiceSetting(key, label,
      [value]() { return (long)*value; }, [value](long v) { *value = (T)v; }, choices, def, help, valid)));
  }

  // From a static table: { {1, "One"}, {2, "Two"} }
  template<typename T, size_t N>
  CChoiceSetting& addChoice(const char *key, const char *label, T *value, const setting_choice_t (&table)[N],
      long def, const char *help = nullptr) {
    return addChoice(key, label, value, [&table](uint8_t i, long &v, String &l) {
      if (i >= N) return false;
      v = table[i].value;
      l = table[i].label;
      return true;
    }, def, help);
  }

  CSetting* find(const char *key) const;
  const std::vector<CSetting*>& all() const { return settings; }

  void load();     // From NVS; defaults for what's missing or invalid
  void save();
  void wipe();     // Erases everything in the namespace

  void toJson(JsonObject json) const;    // Exported settings (GET /config)
  // Applies the settings present in json (unknown keys are ignored), all or nothing: if one isn't
  // valid, none change and error says which and why
  bool fromJson(JsonObjectConst json, String &error);
  // A page's fieldsets, one per group, for the settings on it (nullptr = the Device page)
  void printForm(Print &out, const char *page = nullptr) const;
  bool hasPage(const char *page) const;   // Any setting on that page

  // Raw access to the namespace for the base's own bookkeeping (factory reset counter)
  uint8_t getByte(const char *nvsKey, uint8_t def);
  void putByte(const char *nvsKey, uint8_t value);

private:
  std::vector<CSetting*> settings;
  const char *currentGroup = nullptr;
  const char *currentPage = nullptr;
};

// The registry, with the base's settings already in it
CSettings& CONFIG_settings();

// Text made safe to put in HTML, inside an element or a quoted attribute
String HTML_escape(const char *text);
