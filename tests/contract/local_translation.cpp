#include "../../src/windows/local_translation.hpp"
#include <iostream>
using namespace clipvionyx::local;
int main() {
  auto check=[](View en, View ja){
    auto r=translate(en);
    return r.translated && !r.unknown && !r.tooLong && r.text==ja;
  };
  if (!check(L"Please open the file.",L"ファイルを開いてください。") ||
      !check(L"Please do not close this window.",L"このウィンドウを閉じないでください。") ||
      !check(L"Are you sure you want to delete the selected items?",L"選択した項目を削除しますか？") ||
      !check(L"Do not delete your backup!", L"バックアップを削除しないでください！") ||
      !check(L"Failed to open file. Please try again.",L"ファイルを開けませんでした。 もう一度お試しください。") ||
      !check(L"Ｐｌｅａｓｅ　ｓａｖｅ　ｔｈｅ　ｆｉｌｅ", L"ファイルを保存してください") ||
      !check(L"Open settings\r\nClose the window", L"設定を開く\r\nウィンドウを閉じる") ||
      !check(L"You must close the browser.",L"ブラウザーを閉じる必要があります。") ||
      !check(L"The network is not available.",L"ネットワークを利用できません。")) return 1;
  auto mixed=translate(L"Access denied.\r\n日本語 123\r\nhttps://example.org/A?b=3");
  if (mixed.translated!=1 || mixed.unknown!=2 ||
      mixed.text!=L"アクセスが拒否されました。\r\n日本語 123\r\nhttps://example.org/A?b=3") return 2;
  for (auto s : {L"",L"免責事項",L"You should never delete your backup.",
                 L"never save file",L"Please do not under any circumstances\nDelete file.",
                 L"Do not\nunder any circumstances\nOpen the folder.",L"Do not\r\nDelete file.",L"Do not\nOpen the folder.", L"Do not open file unless you are sure.",L"☂"})
    if (!translate(s).text.empty()) return 3;
  if (!translate(std::wstring(32769,L'X')).tooLong) return 4;
  auto wrapped=translate(L"Error.\nPlease never try to\nDelete your backup.\nPlease try again.");
  if (wrapped.text!=L"エラー。\nPlease never try to\nDelete your backup.\nもう一度お試しください。" ||
      wrapped.unknown!=2 || wrapped.translated!=2) return 5;
  std::cout << "local OCR phrase translation contract verified\n";
}

