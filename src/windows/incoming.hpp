#pragma once
#include "media.hpp"
#include "drop_policy.hpp"
#include <functional>
#include <objidl.h>
#include <oleidl.h>
namespace clipvionyx::incoming {
struct Batch {
 std::vector<Payload> entries;
 std::vector<std::wstring> names; // short-lived local confirmation only
 unsigned duplicates{}, skipped{}, images{}, metadata{};
};
// The caller owns this registration for the lifetime of the HWND; no drag object
// is retained after Drop returns. No clipboard reads/writes or MOVE effect.
struct Registration {
 HWND hwnd{};
 ~Registration(){if(hwnd)RevokeDragDrop(hwnd);}
 bool bind(HWND, std::function<bool()>, std::function<bool(std::vector<std::wstring>)>);
};
Batch prepare(const std::vector<std::wstring>&,const std::function<bool()>& cancelled = {});
}
