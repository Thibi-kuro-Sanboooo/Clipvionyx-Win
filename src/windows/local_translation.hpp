#pragma once
#include <algorithm>
#include <string>
#include <string_view>

// High-precision, bounded English -> Japanese translation for OCR of desktop
// software. No partial word substitution: in particular a negation must never
// turn into an affirmative instruction. No files, service or worker of its own.
namespace clipvionyx::local {
using View = std::wstring_view;
struct Pair { View en, ja; };
struct Result {
  std::wstring text;
  unsigned translated{}, unknown{};
  bool tooLong = false;
};
inline std::wstring normal(View s) {
  std::wstring out;
  for (wchar_t c : s) {
    if (c >= 0xff01 && c <= 0xff5e) c -= 0xfee0;
    if (c >= L'A' && c <= L'Z') c += L'a'-L'A';
    if (c == L'’') c = L'\'';
    if (c == L' ' || c == L'\t' || c == L'　') {
      if (!out.empty() && out.back() != L' ') out += L' ';
    } else out += c;
  }
  if (!out.empty() && out.back() == L' ') out.pop_back();
  return out;
}
inline View noun(View s) {
  static constexpr Pair words[] = {
    {L"file",L"ファイル"},{L"files",L"ファイル"},{L"folder",L"フォルダー"},
    {L"document",L"文書"},{L"documents",L"文書"},{L"image",L"画像"},
    {L"images",L"画像"},{L"picture",L"画像"},{L"picture file",L"画像ファイル"},
    {L"screenshot",L"スクリーンショット"},{L"window",L"ウィンドウ"},
    {L"dialog",L"ダイアログ"},{L"page",L"ページ"},{L"tab",L"タブ"},
    {L"clipboard",L"クリップボード"},{L"clipboard history",L"クリップボードの履歴"},
    {L"history",L"履歴"},{L"search history",L"検索履歴"},{L"preferences",L"設定"},
    {L"settings",L"設定"},{L"changes",L"変更"},{L"backup",L"バックアップ"},
    {L"account",L"アカウント"},{L"user name",L"ユーザー名"},{L"username",L"ユーザー名"},
    {L"password",L"パスワード"},{L"email",L"メール"},{L"email address",L"メールアドレス"},
    {L"network",L"ネットワーク"},{L"network connection",L"ネットワーク接続"},
    {L"internet connection",L"インターネット接続"},{L"connection",L"接続"},
    {L"server",L"サーバー"},{L"network settings",L"ネットワーク設定"},
    {L"application",L"アプリ"},{L"app",L"アプリ"},{L"program",L"プログラム"},
    {L"computer",L"コンピューター"},{L"pc",L"PC"},{L"device",L"デバイス"},
    {L"browser",L"ブラウザー"},{L"update",L"更新"},{L"updates",L"更新"},
    {L"installation",L"インストール"},{L"download",L"ダウンロード"},
    {L"language",L"言語"},{L"text",L"テキスト"},{L"selected text",L"選択したテキスト"},
    {L"selected files",L"選択したファイル"},{L"selected items",L"選択した項目"},
    {L"item",L"項目"},{L"items",L"項目"},{L"data",L"データ"},{L"link",L"リンク"},
    {L"notification",L"通知"},{L"notifications",L"通知"},{L"cache",L"キャッシュ"},
    {L"message",L"メッセージ"},{L"help",L"ヘルプ"},{L"details",L"詳細"},
    {L"error",L"エラー"},{L"warning",L"警告"},{L"privacy",L"プライバシー"},
    {L"security",L"セキュリティ"},{L"version",L"バージョン"},{L"all",L"すべて"}
  };
  for (auto w : words) if (s == w.en) return w.ja;
  return {};
}
inline std::wstring subject(View s) {
  for (auto a : {L"the ",L"a ",L"an ",L"your "})
    if (s.starts_with(a)) return std::wstring(noun(s.substr(View(a).size())));
  for (auto a : {L"this ",L"these ",L"new ",L"all "}) {
    if (!s.starts_with(a)) continue;
    auto n=noun(s.substr(View(a).size()));
    if (!n.empty()) return std::wstring(a[0]==L'n'?L"新しい":a[0]==L'a'?L"すべての":L"この")+std::wstring(n);
  }
  return std::wstring(noun(s));
}
inline std::wstring sentence(View s) {
  static constexpr Pair fixed[] = {
    {L"hello",L"こんにちは"},{L"hello world",L"こんにちは、世界"},{L"hello, world",L"こんにちは、世界"},
    {L"welcome",L"ようこそ"},{L"good morning",L"おはようございます"},{L"good evening",L"こんばんは"},
    {L"thank you",L"ありがとうございます"},{L"thank you very much",L"どうもありがとうございます"},
    {L"thank you for your help",L"ご協力ありがとうございます"},{L"nice to meet you",L"はじめまして"},
    {L"please wait",L"お待ちください"},{L"please wait..",L"お待ちください"},
    {L"yes",L"はい"},{L"no",L"いいえ"},{L"cancel",L"キャンセル"},{L"close",L"閉じる"},
    {L"next",L"次へ"},{L"back",L"戻る"},{L"finish",L"完了"},{L"continue",L"続行"},
    {L"retry",L"再試行"},{L"try again",L"もう一度お試しください"},
    {L"please try again",L"もう一度お試しください"},{L"please try again later",L"後でもう一度お試しください"},
    {L"please try again in a few minutes",L"数分後にもう一度お試しください"},
    {L"please check your internet connection and try again",L"インターネット接続を確認してからもう一度お試しください"},
    {L"something went wrong",L"問題が発生しました"},{L"an error occurred",L"エラーが発生しました"},
    {L"an unexpected error occurred",L"予期しないエラーが発生しました"},
    {L"access denied",L"アクセスが拒否されました"},{L"access is denied",L"アクセスが拒否されました"},
    {L"permission denied",L"権限がありません"},{L"connection timed out",L"接続がタイムアウトしました"},
    {L"connection failed",L"接続に失敗しました"},{L"no internet connection",L"インターネット接続がありません"},
    {L"out of memory",L"メモリが不足しています"},{L"not enough disk space",L"ディスク容量が不足しています"},
    {L"no results found",L"一致する結果はありません"},{L"no items found",L"項目が見つかりません"},
    {L"sign in",L"サインイン"},{L"sign out",L"サインアウト"},{L"forgot password",L"パスワードを忘れた場合"},
    {L"check for updates",L"更新を確認"},{L"a new version is available",L"新しいバージョンを利用できます"},
    {L"restart now",L"今すぐ再起動"},{L"not now",L"今はしない"},{L"learn more",L"詳しく見る"},
    {L"read more",L"続きを読む"},{L"click here",L"ここをクリック"},
    {L"click here to continue",L"ここをクリックして続行してください"},
    {L"do not turn off your computer",L"コンピューターの電源を切らないでください"},
    {L"this action cannot be undone",L"この操作は元に戻せません"},
    {L"undo",L"元に戻す"},{L"redo",L"やり直す"},{L"save as",L"名前を付けて保存"},
    {L"copy to clipboard",L"クリップボードにコピー"},{L"copied to clipboard",L"クリップボードにコピーしました"},
    {L"paste",L"貼り付け"},{L"cut",L"切り取り"},{L"search",L"検索"},{L"view",L"表示"},
    {L"general",L"一般"},{L"advanced",L"詳細設定"},{L"dark mode",L"ダークモード"},
    {L"privacy policy",L"プライバシーポリシー"},{L"terms of use",L"利用規約"}
  };
  for (auto p:fixed) if (p.en == s) return std::wstring(p.ja);
  static constexpr Pair actions[] = {
    {L"save",L"保存"},{L"open",L"開く"},{L"close",L"閉じる"},{L"edit",L"編集"},
    {L"select",L"選択"},{L"choose",L"選択"},{L"delete",L"削除"},{L"copy",L"コピー"},
    {L"clear",L"消去"},{L"remove",L"削除"},{L"install",L"インストール"},
    {L"download",L"ダウンロード"},{L"upload",L"アップロード"},{L"update",L"更新"},
    {L"enter",L"入力"},{L"check",L"確認"},{L"restart",L"再起動"},{L"change",L"変更"},
    {L"create",L"作成"},{L"restore",L"復元"},{L"enable",L"有効に"},{L"disable",L"無効に"}
  };
  static constexpr Pair modes[] = {
    {L"are you sure you want to ",L"しますか"},{L"do you want to ",L"しますか"},
    {L"would you like to ",L"しますか"},{L"please do not ",L"しないでください"},
    {L"do not ",L"しないでください"},{L"don't ",L"しないでください"},
    {L"please ",L"してください"},{L"cannot ",L"できません"},
    {L"can't ",L"できません"},{L"unable to ",L"できません"},
    {L"could not ",L"できませんでした"},{L"failed to ",L"できませんでした"},
    {L"you can ",L"できます"},{L"you must ",L"する必要があります"}
  };
  View suffix;
  for (auto mode:modes) if (s.starts_with(mode.en)) { s.remove_prefix(mode.en.size()); suffix=mode.ja; break; }
  for (auto p:actions) {
    if (s == p.en && suffix.empty()) return std::wstring(p.ja);
    if (!s.starts_with(p.en) || s.size() <= p.en.size() || s[p.en.size()]!=L' ') continue;
    auto obj=subject(s.substr(p.en.size()+1));
    if (obj.empty()) continue;
    if (p.en==L"open" || p.en==L"close") {
      if (suffix.empty()) return obj+L"を"+std::wstring(p.ja);
      const auto verb = p.en==L"open" ? L"開" : L"閉じ";
      auto tail=suffix.substr(1);
      if (suffix.starts_with(L"でき")) return obj+L"を"+verb+(p.en==L"open"?L"け":L"られ")+std::wstring(suffix.substr(2));
      if (suffix.starts_with(L"する")) return obj+L"を"+std::wstring(p.ja)+std::wstring(suffix.substr(2));
      return obj+L"を"+verb+(p.en==L"open"?(suffix.starts_with(L"して")?L"い":suffix.starts_with(L"しな")?L"か":L"き"):L"")+std::wstring(tail);
    }
    return obj+L"を"+std::wstring(p.ja)+std::wstring(suffix);
  }
  if (!suffix.empty()) return {};
  static constexpr Pair states[] = {
    {L" not found",L"が見つかりません"},{L" is missing",L"がありません"},
    {L" is invalid",L"が無効です"},{L" is required",L"が必要です"},{L" is empty",L"が空です"},
    {L" is not available",L"を利用できません"},{L" is available",L"を利用できます"},
    {L" already exists",L"は既に存在します"},{L" is in use",L"は使用中です"},
    {L" has been saved",L"を保存しました"},{L" was saved",L"を保存しました"},
    {L" is complete",L"が完了しました"},{L" failed",L"に失敗しました"}
  };
  for (auto p:states) if (s.ends_with(p.en)) {
    auto obj=subject(s.substr(0,s.size()-p.en.size()));
    if (!obj.empty()) return obj+std::wstring(p.ja);
  }
  return subject(s);
}
inline Result translate(View original) {
  Result out;
  if (original.size()>32768) { out.tooLong=true; return out; }
  bool blocked=false;
  auto token=[&](View src){
    const auto lead=src.find_first_not_of(L" \t　");
    if (lead==View::npos) { out.text+=src; return false; }
    const auto end=src.find_last_not_of(L" \t　")+1;
    auto key=normal(src.substr(lead,end-lead));
    auto ja=blocked ? std::wstring{} : sentence(key);
    // In OCR a negative command may wrap just before a verb. Abstain rather
    // than translate a standalone second line as an affirmative command.
    blocked = key==L"never" || key.ends_with(L" never") || key==L"not" ||
              key.ends_with(L" not") || key.ends_with(L"n't") || key.ends_with(L"cannot") ||
              key.ends_with(L"unable to") || key.ends_with(L"failed to");
    if (ja.empty()) {
      ++out.unknown;
      out.text+=src;
    } else {
      ++out.translated;
      out.text+=src.substr(0,lead); out.text+=ja; out.text+=src.substr(end);
    }
    return !ja.empty();
  };
  std::size_t start=0;
  for(std::size_t i=0;i<original.size();++i) {
    const wchar_t ch=original[i];
    const bool point=ch==L'.'||ch==L'!'||ch==L'?';
    if (ch!=L'\r' && ch!=L'\n' && !(point && (i+1==original.size() ||
         View(L" \t\r\n").find(original[i+1])!=View::npos))) continue;
    const auto converted=token(original.substr(start,i-start));
    out.text+= converted && point ? (ch==L'.'? L'。' : ch==L'!'?L'！':L'？') : ch;
    start=i+1;
  }
  token(original.substr(start));
  if (!out.translated) out.text.clear();
  return out;
}
} // namespace clipvionyx::local

