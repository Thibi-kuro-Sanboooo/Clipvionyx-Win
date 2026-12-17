#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <sstream>

namespace clipvionyx::ui {
// Same numeric values as the Win32 MOD_* and virtual-key constants.
// Do not install a hook or intercept ordinary typing for shortcut capture.
struct Shortcut {
  unsigned mods = 3, key = 'V';
  bool operator==(const Shortcut &) const = default;
  static Shortcut preset(int n) {
    return {n == 1 ? 6u : 3u, n == 2 ? unsigned('B') : unsigned('V')};
  }
  int legacy() const {
    return *this == preset(1) ? 1 : *this == preset(2) ? 2 : 0;
  }
  std::string name() const {
    std::string text;
    if (mods & 2) text+="Ctrl+";
    if (mods & 1) text+="Alt+";
    if (mods & 4) text+="Shift+";
    if (key>=112) text+="F"+std::to_string(key-111);
    else text+=static_cast<char>(key);
    return text;
  }
  static std::optional<Shortcut> parse(std::string_view input) {
    if (input.empty() || input.size()>48) return {};
    unsigned mask=0;
    for (;;) {
      const auto sep = input.find('+');
      auto segment = input.substr(0,sep);
      while (segment.starts_with(' ')) segment.remove_prefix(1);
      while (segment.ends_with(' ')) segment.remove_suffix(1);
      std::string part(segment);
      for (auto &ch : part)
        if (ch>='a' && ch<='z') ch=static_cast<char>(ch-'a'+'A');
      if (sep == input.npos) {
        if (mask!=3 && mask!=5 && mask!=6 && mask!=7) return {};
        if (part.size()==1 && ((part[0]>='A' && part[0]<='Z') ||
                              (part[0]>='0' && part[0]<='9')))
          return Shortcut{mask, unsigned(part[0])};
        for (unsigned i=1; i<=11; ++i)
          if (part=="F"+std::to_string(i)) return Shortcut{mask,111+i};
        return {};
      }
      const unsigned bit=part=="CTRL" ? 2 : part=="ALT" ? 1 : part=="SHIFT" ? 4 : 0;
      if (!bit || (mask&bit)) return {};
      mask|=bit;
      input.remove_prefix(sep+1);
    }
  }
};
struct Extensions {
  Shortcut call;
  bool autoIndex{};
  static Extensions load(std::istream &in,int legacy) {
    const Extensions fallback{Shortcut::preset(legacy),false};
    std::string mode,key,extra;
    if (!(in>>mode>>key) || (mode!="index-on" && mode!="index-off") || (in>>extra))
      return fallback;
    const auto parsed=Shortcut::parse(key);
    if (!parsed || parsed->name()!=key || parsed->legacy()!=legacy) return fallback;
    return {*parsed,mode=="index-on"};
  }
  std::string save() const { return std::string(autoIndex?"index-on ":"index-off ")+call.name(); }
};
enum class Switch { ready, busy, saveFailure, savedReleaseFailed, rollbackReleaseFailed, blocked };
struct Binding {
  Shortcut value;
  int active{};
  int pendingRelease{}; // never reuse a slot whose removal has not succeeded
  bool matches(int id,unsigned mods,unsigned key) const {
    return active && active==id && value.mods==(mods & ~0x4000u) && value.key==key;
  }
  template<class Bind, class Save, class Release>
  Switch change(Shortcut next, Bind bind, Save save, Release release) {
    if (pendingRelease && !release(pendingRelease)) return Switch::blocked;
    pendingRelease=0;
    if (active && value==next) return Switch::ready;
    const int staged=active==1 ? 2 : 1;
    // Keep the old registration live until both new registration and atomic
    // persistence succeed. Discard stale events by ID, modifiers AND key.
    if (!bind(staged,next)) return Switch::busy;
    const auto old=value;
    value=next;
    try { save(); }
    catch (...) {
      value=old;
      if (release(staged)) return Switch::saveFailure;
      pendingRelease=staged;
      return Switch::rollbackReleaseFailed;
    }
    const int previous=active;
    active=staged;
    if (previous && !release(previous)) {
      pendingRelease=previous;
      return Switch::savedReleaseFailed;
    }
    return Switch::ready;
  }
};
} // namespace clipvionyx::ui
