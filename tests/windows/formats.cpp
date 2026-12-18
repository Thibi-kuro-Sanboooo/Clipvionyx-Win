#include "private_clipboard.inc"
int main() {
  using namespace clipvionyx;
  HWND h = (HWND)1;
  auto read = [&] { return capture(h, 45, {}); };
  std::string body = "原文📎\r\n確認";
  if (!publish(h, body) ||
      std::get<std::string>(std::get<Event>(read()).payload) != body)
    return 1;
  fixture::busy = true;
  if (std::get<Skip>(read()) != Skip::busy)
    return 2;
  fixture::busy = false;
  if (std::get<Skip>(capture(h, 44, {})) != Skip::changed)
    return 3;
  fixture::owner = h;
  if (std::get<Skip>(read()) != Skip::ignored)
    return 4;
  fixture::owner = nullptr;
  DWORD zero = 0;
  fixture::add(RegisterClipboardFormat(L"CanIncludeInClipboardHistory"), &zero,
               4);
  if (std::get<Skip>(read()) != Skip::ignored)
    return 5;
  BITMAPINFOHEADER header{40, 2, 2, 1, 32};
  Image image{Encoding::dib, 2, 2, std::vector<BYTE>(56, 0x70)};
  memcpy(image.bytes.data(), &header, 40);
  if (!publish(h, image) ||
      std::get<Image>(std::get<Event>(read()).payload).bytes != image.bytes)
    return 6;
  DROPFILES hd{sizeof(DROPFILES), {}, FALSE, TRUE};
  const wchar_t paths[] =
      L"Q:\\synthetic\\sample.zip\0Q:\\synthetic\\sample2.zip\0";
  std::vector<BYTE> drop(sizeof(hd) + sizeof(paths));
  memcpy(drop.data(), &hd, sizeof(hd));
  memcpy(drop.data() + sizeof(hd), paths, sizeof(paths));
  fixture::add(CF_HDROP, drop.data(), drop.size());
  DWORD cut = 2;
  fixture::add(RegisterClipboardFormat(L"Preferred DropEffect"), &cut, 4);
  auto files = std::get<Files>(std::get<Event>(read()).payload);
  if (files.operation != Operation::cut || files.items.size() != 2 ||
      files.items[1].name != "sample2.zip")
    return 7;
  fixture::add(
      RegisterClipboardFormat(L"ExcludeClipboardContentFromMonitorProcessing"),
      &zero, 4);
  if (std::get<Skip>(read()) != Skip::ignored)
    return 8;
  fixture::clear();
  return 0;
}
