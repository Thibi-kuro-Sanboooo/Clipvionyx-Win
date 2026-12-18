#pragma once
#include "batch.hpp"
#include <map>
#include <string_view>
#include <utility>

namespace clipvionyx::ui {
// Only ordinary text history can be joined. ID order, click order and the
// sequential-paste queue preference are all independent of display order.
enum class TextAction { down, up, compare };
struct TextPlan {
  TextAction action;
  Batch::Ids page, ordered;
  bool operator==(const TextPlan &) const = default;
};
inline std::optional<TextPlan> planText(const Batch &b, const Batch::Ids &page,
                                       TextAction action, bool ephemeral) {
  if (ephemeral || b.tab != 0 || b.confirm || !b.total() ||
      (action == TextAction::compare && b.total() != 2) ||
      page.size() > 36 || b.ids.size() > page.size()) return {};
  TextPlan plan{action, page, {}};
  for (auto i = page.begin(); i != page.end(); ++i) {
    if (*i <= 0 || std::find(page.begin(), i, *i) != i) return {};
    if (b.has(*i)) plan.ordered.push_back(*i);
  }
  if (plan.ordered.size() != b.ids.size()) return {};
  if(!b.carried.empty()) {
    if(b.total()>512)return {};
    for(auto id:b.carried) {
      if(id<=0 || std::find(page.begin(),page.end(),id)!=page.end())return {};
      plan.ordered.push_back(id);
    }
    // Store::list orders ordinary history by id DESC on all cursor pages.
    std::sort(plan.ordered.begin(),plan.ordered.end(),std::greater<Id>{});
    if(std::adjacent_find(plan.ordered.begin(),plan.ordered.end())!=plan.ordered.end())return {};
  }
  if (action == TextAction::up)
    std::reverse(plan.ordered.begin(), plan.ordered.end());
  return plan;
}
struct TextTicket {
  std::uint64_t revision, serial;
  int generation;
  std::uint32_t clipboard;
  bool current(const TextTicket &now, TextAction action) const {
    return now.revision == revision && now.generation == generation && now.serial == serial &&
           (action == TextAction::compare || (clipboard && clipboard == now.clipboard));
  }
};
enum class TextError { ok, missing, invalid, tooBig, tooManyLines };
struct TextResult {
  TextError error;
  std::string value;
};
inline constexpr size_t joinBytes = 16 * 1024 * 1024, diffBytes = 256 * 1024;
inline constexpr size_t diffLines = 1024;

// Line LCS, memory capped at (1025 * 1025) uint16_t cells. Normalize only
// newline spelling; a terminal newline, blank lines and indentation count.
inline TextResult lineDiff(std::string_view a, std::string_view b) {
  if (a.size() > diffBytes || b.size() > diffBytes - a.size())
    return {TextError::tooBig, {}};
  struct Line { std::string_view text; size_t symbol; };
  std::map<std::string_view, size_t> symbols;
  auto split = [&](std::string_view s) {
    std::vector<Line> lines;
    while (lines.size() <= diffLines) {
      const auto n = s.find_first_of("\r\n");
      const auto text = s.substr(0,n);
      lines.push_back({text, symbols.emplace(text, symbols.size()).first->second});
      if (n == s.npos) break;
      const bool crlf = s[n] == '\r' && n + 1 < s.size() && s[n+1] == '\n';
      s.remove_prefix(n + (crlf ? 2 : 1));
    }
    return lines;
  };
  const auto x = split(a), y = split(b);
  if (x.size() > diffLines || y.size() > diffLines)
    return {TextError::tooManyLines, {}};
  std::vector<std::uint16_t> cells((x.size()+1)*(y.size()+1));
  auto length = [&](size_t i, size_t j) -> std::uint16_t& {
    return cells[i * (y.size()+1) + j];
  };
  for (size_t i=x.size(); i-- > 0;)
    for (size_t j=y.size(); j-- > 0;)
      length(i,j) = x[i].symbol == y[j].symbol
          ? static_cast<std::uint16_t>(1+length(i+1,j+1))
          : std::max(length(i+1,j),length(i,j+1));
  std::string result;
  auto emit = [&](char op, size_t line, const Line &v) {
    if (!result.empty()) result += "\r\n";
    result += op;
    result += std::to_string(line+1) + "  ";
    result.append(v.text);
  };
  size_t i=0, j=0;
  while (i < x.size() || j < y.size()) {
    if (i < x.size() && j < y.size() && x[i].symbol == y[j].symbol) {
      ++i; ++j;
    } else if (i < x.size() && (j == y.size() || length(i+1,j) >= length(i,j+1))) {
      emit('-',i,x[i]); ++i;
    } else {
      emit('+',j,y[j]); ++j;
    }
  }
  return {TextError::ok, std::move(result)};
}
template<class Read> TextResult collectText(const TextPlan &plan, Read read) {
  const bool compare = plan.action == TextAction::compare;
  if (plan.ordered.empty() || plan.ordered.size() > 512 ||
      (compare && plan.ordered.size() != 2)) return {TextError::invalid, {}};
  const auto limit = compare ? diffBytes : joinBytes;
  std::string value;
  for (auto id : plan.ordered) {
    if (id <= 0) return {TextError::invalid, {}};
    auto r = read(id);
    const auto *item = std::get_if<Event>(&r);
    if (!item) return {TextError::missing, {}};
    auto s = std::get_if<std::string>(&item->payload);
    if (!s || s->empty() || s->find('\0') != s->npos) return {TextError::invalid, {}};
    const size_t gap = compare || value.empty() ? 0 : 2;
    if (gap > limit - value.size() || s->size() > limit - value.size() - gap)
      return {TextError::tooBig, {}};
    if (compare && !value.empty()) return lineDiff(value,*s);
    if (gap) value += "\r\n";
    value += *s;
  }
  return {TextError::ok,std::move(value)};
}
} // namespace clipvionyx::ui
