# qScreenRec：給 Claude 的工作規則

Windows 10/11 常駐系統匣的螢幕錄影程式（C++17、Qt 6 Widgets、DXGI／GDI 擷取、以子行程執行 LGPL 版 `ffmpeg.exe` 編碼），以 MSIX 上架 Microsoft Store。

- 架構、模組清單、相依關係、修改影響矩陣：[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- 逐模組回歸檢查清單與冒煙測試：[docs/REGRESSION_CHECKLIST.md](docs/REGRESSION_CHECKLIST.md)

## 必守規則：每次修改功能或修 bug

1. **動手前**：到 ARCHITECTURE.md §6「修改影響矩陣」找出受影響的模組、要跑的自動測試與手動段落，寫進計畫與 PR。
2. **改完必跑自動化測試**：`scripts\test.ps1`；動到 REC／CAP／DXGI／GDI／FF／WM、`qScreenRec.manifest` 或建置設定時加 `-Integration`。失敗就先修好再推送；**不可跳過、停用、刪除或放寬測試來讓它變綠**。
3. **跑手動檢查**：冒煙測試 S（每次必跑）＋矩陣列出的段落。需要使用者動手的項目，明確列出請使用者執行，不要假裝已測。
4. **記錄結果**：依 REGRESSION_CHECKLIST.md §6 範本寫進 PR 描述（PR 範本已內建）。
5. **同步補測試**：新功能或修 bug 時，可自動化的寫進 `tests/`，做不到的在檢查清單加一列（新代號，不重複使用舊代號）。新增模組或設定欄位時，更新 ARCHITECTURE.md（模組表、§5.2 機碼表、§6 矩陣）與 `tst_settings` 的機碼清單。
6. **一次只優化一個模組**：一個模組一個分支／PR，動手前先確認該模組的測試全綠（建議順序見 ARCHITECTURE.md §7）。

## 在哪裡編譯與測試

- 雲端容器是 Linux，**無法編譯本專案**（CMake 只接受 WIN32）。完整編譯與測試一律在使用者電腦 DESKTOP-J9UP106 的 `C:\Users\mm579\MonitorCapture\qScreenRec` 執行（Remote Control）。
- 雲端只能用 apt 的 Qt 6 編譯跨平台測試（`tst_settings`、`tst_ffmpeg`、`tst_watermark`、`tst_license`、`tst_hotkeyedit`）做快速檢查，不能取代 Windows 上的完整測試。

## 同步規則

- 推上 GitHub 的任何檔案更新，也要同步到使用者電腦 `C:\Users\mm579\MonitorCapture\qScreenRec`（該資料夾不是 git repo，請逐檔同步）。

## 慣例

- 文件與註解用繁體中文。介面原文是英文，翻譯在 `i18n/qscreenrec_zh_TW.ts`；改了 `tr()` 字串要跑 `lupdate` 並補翻譯。
- `.ps1` 一律 UTF-8 with BOM＋CRLF（使用者電腦預設碼頁是 Big5）。
- 只能附 LGPL 版 ffmpeg（`third_party\ffmpeg`）。使用者 PATH 上的 ffmpeg 是 GPL 版，不可打包。不使用 libopenh264。
- Store 保留名稱「qScreenRec 螢幕畫面錄製」：MSIX DisplayName 與兩份 listing 必須完全一致；Partner Center 身分值是 `scripts/build_msix.ps1` 的預設值。
- 版本號三處要一致：`CMakeLists.txt` 的 `project(... VERSION)`、`build_msix.ps1` 的 `-Version` 預設值、`store/update_<版本>.md`。
- 設定機碼名稱與列舉數值是跨版本契約；要改就寫一次性遷移（參考 `settings.cpp` 的 `monitorMigrated`、`hotkeyMigrated`）。
