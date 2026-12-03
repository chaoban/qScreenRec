# qScreenRec 軟體架構與模組地圖

> 用途：改功能或修 bug 前，先在這裡查「這個模組做什麼、誰依賴它、改了要重測什麼」。
> 搭配 [回歸檢查清單](REGRESSION_CHECKLIST.md) 與自動化測試（`scripts\test.ps1`）一起使用。
> 以 1.0.1 原始碼整理（2026-12-03）。新增或拆分模組時，請同步更新本文件。

## 1. 總覽

qScreenRec 是常駐系統匣的 Windows 螢幕錄影程式，分成四層：

| 層 | 模組 | 說明 |
|---|---|---|
| 進入點與主控 | `main.cpp`、`App` | 啟動檢查、系統匣、快捷鍵、倒數、串起錄影流程與各視窗 |
| 介面 | `ui/` | 設定、關於、說明視窗、快捷鍵輸入框、倒數外框、深色主題 |
| 核心邏輯 | `core/` | 設定、錄影引擎、FFmpeg 介接、浮水印、快捷鍵、授權、開機啟動 |
| 擷取 | `capture/` | 螢幕清單、DXGI Desktop Duplication、GDI 備援 |

外部相依：Qt 6.4 以上（Core / Gui / Widgets）、Win32（d3d11、dxgi、dwmapi、winmm、user32、gdi32、shell32、advapi32），以及以子行程執行的 **LGPL 版 `ffmpeg.exe`**（不連結 FFmpeg 函式庫）。

## 2. 模組相依圖

實線＝直接呼叫（`#include`），虛線＝跨行程。箭頭方向是「誰依賴誰」。

```mermaid
flowchart TD
    MAIN["main.cpp<br/>進入點"] --> APP["App<br/>主控"]
    MAIN --> SET
    MAIN --> THEME

    APP --> SET["AppSettings<br/>設定"]
    APP --> HK["GlobalHotkey<br/>全域快捷鍵"]
    APP --> REC["Recorder<br/>錄影引擎"]
    APP --> FF["FFmpeg<br/>介接"]
    APP --> CAP["Capturer<br/>螢幕清單"]
    APP --> AS["AutoStart<br/>開機啟動"]
    APP --> UISET["SettingsDialog<br/>設定視窗"]
    APP --> ABOUT["AboutDialog<br/>關於"]
    APP --> HELP["HelpDialog<br/>說明 F1"]
    APP --> FRAME["ScreenFrame<br/>倒數外框"]
    APP --> THEME["Theme<br/>深色主題"]

    REC --> CAP
    REC --> DXGI["DxgiCapturer"]
    REC --> GDI["GdiCapturer"]
    REC --> FF
    REC --> WM["Watermark<br/>浮水印"]
    REC --> SET
    CAP --> DXGI
    CAP --> GDI
    FF --> SET
    WM --> SET

    UISET --> SET & CAP & AS & WM & UIHK["HotkeyEdit<br/>快捷鍵輸入框"] & THEME
    UISET -. "只用 EncoderInfo 結構" .-> FF
    ABOUT --> LIC["License<br/>授權"] & THEME
    HELP --> THEME
    FRAME --> THEME

    REC -. "stdin 管線傳送 bgr0 原始畫面" .-> FFEXE[("ffmpeg.exe")]
    FF -. "QProcess：版本、偵測編碼器" .-> FFEXE
```

**沒有被任何模組依賴的葉節點**（改動影響最小）：`License`、`HotkeyEdit`、`ScreenFrame`、`HelpDialog`、`AboutDialog`。
**被最多模組依賴的節點**（改動影響最大）：`AppSettings`（6 個）、`Theme`（6 個）、`Capturer`（3 個）。

## 3. 模組清單

| 代號 | 模組 | 檔案 | 職責 | 對外介面（重點） | 依賴 | 被誰使用 | 執行緒 | 自動化測試 |
|---|---|---|---|---|---|---|---|---|
| MAIN | 進入點 | `src/main.cpp` | 建立 QApplication、套主題、單一執行個體鎖、檢查系統匣、解析 `--minimized` | `main()` | App、SET、THEME | — | UI | 只有編譯檢查 |
| APP | 主控 | `src/app.h/.cpp` | 系統匣選單與圖示閃爍、全域快捷鍵觸發、倒數與目標螢幕判斷、啟動／停止錄影、FFmpeg 背景偵測、開各視窗、F1、語言切換、登出前停止錄影 | `toggleRecording()`、`showSettings(tab)`（0 錄影／1 浮水印／2 一般）、`showHelp()`、`showAbout()`、`openOutputFolder()`、`quit()` | 幾乎全部 | MAIN | UI＋偵測執行緒 | 間接（設定視窗分頁順序） |
| SET | 設定 | `src/core/settings.h/.cpp` | 所有設定值的結構、預設值、QSettings 讀寫、範圍檢查、版本遷移 | `AppSettings` 欄位、`load()`、`save()`、`defaultOutputDir()`、`effectiveLanguage()`、`fileExtension()`、`targetHeight()`；列舉 `VideoFormat`／`Resolution`／`Quality`／`WatermarkPosition` | Qt | MAIN、APP、REC、FF、WM、UISET | 任一 | `tst_settings`、`tst_settingsdialog` |
| HK | 全域快捷鍵 | `src/core/hotkey.h/.cpp` | 以 Win32 `RegisterHotKey` 註冊，透過原生事件過濾器收 `WM_HOTKEY` | `setShortcut()`（失敗＝無效或被佔用）、`unregister()`、`isRegistered()`、`toNative()`、訊號 `activated()` | user32 | APP | UI | `tst_hotkey` |
| FF | FFmpeg 介接 | `src/core/ffmpeg.h/.cpp` | 尋找 ffmpeg.exe、讀版本、實際試編碼偵測可用的 H.264 編碼器、計算輸出尺寸、組出錄影與 GIF 轉檔參數 | `locate()`、`version()`、`probeEncoders()`、`knownEncoders()`、`displayName()`、`outputSize()`、`buildArgs()`、`gifPaletteArgs()`、`gifEncodeArgs()`；結構 `EncoderInfo` | SET | APP、REC、UISET | 偵測在背景執行緒 | `tst_ffmpeg`、`tst_recorder_integration` |
| REC | 錄影引擎 | `src/core/recorder.h/.cpp` | 背景執行緒依固定影格率取最新畫面 → 合成游標、點擊光圈、浮水印 → 經管線寫給 ffmpeg；處理擷取中斷重試、DXGI↔GDI 切換、磁碟空間、時間上限、GIF 兩階段轉檔、存檔資料夾備援、檔名不重複 | `start(settings, ffmpegPath, encoderId, &error)`、`stop()`、`state()`（Idle／Recording／Finishing）、`elapsedMs()`、`currentFile()`、`usedFallbackFolder()`、`backendName()`；訊號 `stateChanged()`、`finished(file, ok, reason, error)` | CAP、DXGI、GDI、FF、WM、SET、winmm | APP | 公開函式在 UI；錄影在背景執行緒 | `tst_recorder`、`tst_recorder_integration` |
| WM | 浮水印 | `src/core/watermark.h/.cpp` | 把文字預先畫成半透明圖層（白字黑邊），每格只要貼上 | `render(text, frameHeight, opacity)`、`configure()`、`paint()`、`layer()` | SET（列舉、字數上限） | REC、UISET（預覽） | 錄影執行緒＋UI | `tst_watermark` |
| LIC | 授權 | `src/core/license.h/.cpp` | 預留收費介面；1.x 為完整版（所有功能開放） | `License::hasFeature(Feature)`、`editionName()`、`LicenseProvider` | Qt | ABOUT | UI | `tst_license` |
| AS | 開機啟動 | `src/core/autostart.h/.cpp` | 一般版寫 `HKCU\...\Run`；判斷是否為 MSIX（Store 版改由 manifest 的 StartupTask） | `isEnabled()`、`setEnabled()`、`isPackaged()` | kernel32（動態取得） | APP、UISET | UI | `tst_autostart`（唯讀） |
| CAP | 擷取介面／螢幕清單 | `src/capture/capturer.h/.cpp` | 列舉螢幕（主螢幕排第一，其餘由左到右）、判斷滑鼠所在螢幕、把設定值轉成螢幕索引、依序嘗試 DXGI → GDI | `Capturer::monitors()`、`monitorIndexAtCursor()`、`resolveMonitorIndex()`、`create()`；介面 `open()`／`acquire()`／`image()`／`backendName()`；結構 `MonitorInfo` | DXGI、GDI、user32 | APP、REC、UISET | 任一 | `tst_capturer` |
| DXGI | DXGI 擷取 | `src/capture/dxgicapturer.*` | Desktop Duplication；畫面變更、UAC、解析度改變時回報 `Lost` 讓 REC 重開 | `Capturer` 介面 | d3d11、dxgi | CAP、REC | 錄影執行緒 | `tst_capturer`、整合測試 |
| GDI | GDI 擷取 | `src/capture/gdicapturer.*` | `BitBlt` 備援（遠端桌面、部分雙顯卡筆電） | `Capturer` 介面 | gdi32 | CAP、REC | 錄影執行緒 | `tst_capturer` |
| THEME | 深色主題 | `src/ui/theme.*` | Fusion 深色調色盤、樣式表、橘色強調色、深色標題列 | `Theme::apply()`、`darkTitleBar()`、`kAccent` | dwmapi | MAIN、APP、UISET、ABOUT、HELP、FRAME | UI | 無（目視） |
| UISET | 設定視窗 | `src/ui/settingsdialog.*` | 錄影／浮水印／一般三個分頁、浮水印即時預覽、FFmpeg 狀態與編碼器清單 | `SettingsDialog(settings)`、`settings()`、`setCurrentTab()`、`setEncoders()`、`setFfmpegStatus()`；訊號 `helpRequested()`、`ffmpegPathChanged()` | SET、CAP、AS、WM、UIHK、THEME、FF（結構） | APP | UI | `tst_settingsdialog` |
| UIHK | 快捷鍵輸入框 | `src/ui/hotkeyedit.*` | 錄製一組快捷鍵；需含修飾鍵，F2–F24 可單獨使用，F1 保留 | `keySequence()`、`setKeySequence()`；訊號 `keySequenceChanged()` | Qt | UISET | UI | `tst_hotkeyedit` |
| ABOUT | 關於視窗 | `src/ui/aboutdialog.*` | SAISAI Logo、版本、版權、聯絡方式、Qt／FFmpeg LGPL 聲明、授權資訊 | `AboutDialog(language, ffmpegVersion)` | LIC、THEME | APP | UI | 無（目視） |
| HELP | 說明視窗 | `src/ui/helpdialog.*` | 載入 `help_<語言>.html`，代入 `{{HOTKEY}}`、`{{VERSION}}`、`{{ACCENT}}` | `load(language, hotkeyText)` | THEME | APP | UI | 無（目視） |
| FRAME | 倒數外框 | `src/ui/screenframe.*` | 倒數時在目標螢幕畫橘框與螢幕名稱；不接收輸入、不搶焦點 | `ScreenFrame(screen, caption)` | THEME | APP | UI | 無（目視） |
| RES | 資源與翻譯 | `resources/`、`i18n/`、`src/version.h.in`、`resources/app.rc.in`、`resources/qScreenRec.manifest` | 圖示、說明／授權 HTML、繁中翻譯、版本巨集、exe 版本資訊、Per-Monitor V2 DPI 宣告 | — | — | 全部 | — | 無（目視） |
| PKG | 建置與打包 | `CMakeLists.txt`、`scripts/*.ps1`、`packaging/msix/`、`store/` | 編譯、windeployqt、附 LGPL ffmpeg、MSIX 打包、Store 上架文件 | `build.ps1`、`build_msix.ps1`、`fetch_ffmpeg.ps1`、`test.ps1` | — | — | — | `test.ps1` 會順便編譯主程式 |

## 4. 執行期流程

### 4.1 啟動

1. `main()`：建立 `QApplication`（同時讓程式成為 Per-Monitor DPI 感知）→ `Theme::apply()` → `%TEMP%\qScreenRec.lock` 確保只有一份 → 檢查系統匣。
2. `App` 建構：`AppSettings::load()`（含一次性遷移）→ 載入翻譯 → 建立 `Recorder`、`GlobalHotkey`、系統匣選單 → 註冊快捷鍵（失敗時提示並可開「一般」分頁）→ 同步開機啟動 → `refreshFfmpeg()` 在背景執行緒偵測編碼器（1–5 秒）。
3. 非 `--minimized` 時顯示「正在系統匣執行」通知。

### 4.2 錄影

```mermaid
sequenceDiagram
    participant U as 使用者
    participant A as App（UI 執行緒）
    participant R as Recorder（背景執行緒）
    participant C as Capturer（DXGI／GDI）
    participant F as ffmpeg.exe
    U->>A: 按快捷鍵（WM_HOTKEY）
    A->>A: resolveMonitorIndex() 決定目標螢幕（以按下當下的滑鼠位置為準）
    A->>A: 倒數＋ScreenFrame 橘框（多螢幕時）
    A->>R: start(settings, ffmpegPath, encoder)
    R->>R: 檢查 ffmpeg、資料夾可寫（否則改存預設資料夾）、剩餘空間 ≥ 300 MB、產生不重複檔名
    R->>C: create()：DXGI，失敗改 GDI
    R->>F: 啟動（FFmpeg::buildArgs），stdin 管線
    loop 每格（1000/fps 毫秒）
        R->>C: acquire(0) 取最新畫面（沒變就沿用上一張）
        R->>R: 合成點擊光圈、浮水印、游標
        R->>F: 寫入 bgr0 原始畫面（落後時補格，落後超過 1 秒就放棄補格）
    end
    U->>A: 再按快捷鍵
    A->>R: stop()（狀態 Finishing）
    R->>F: 關閉 stdin，等待結束（最多 10 分鐘）
    R->>F: GIF：再跑 palettegen 與 paletteuse 兩次
    R-->>A: finished(file, ok, reason, error)（排隊呼叫回 UI 執行緒）
    A->>U: 「已儲存」通知（點擊開啟資料夾）或錯誤視窗
```

自動停止的原因（`StopReason`）：`User`（使用者）、`TimeLimit`（達到時間上限）、`DiskFull`（剩餘空間 < 150 MB）。

### 4.3 修改設定

設定視窗按「確定」→ `App` 比對新舊設定：開機啟動改了才寫 Run 機碼、快捷鍵改了才重新註冊、FFmpeg 路徑改了才重新偵測、語言改了才重新載入翻譯並更新說明視窗。在設定視窗中改 FFmpeg 路徑會立即重新偵測；按「取消」時恢復原路徑。

### 4.4 結束

「結束」或登出：倒數中先取消；錄影中先 `stop()`，等 `finished` 後才真的結束（`m_quitWhenDone`）。

## 5. 執行緒與持久化資料

### 5.1 執行緒模型

| 執行緒 | 建立者 | 做什麼 | 與 UI 溝通方式 |
|---|---|---|---|
| UI 主執行緒 | Qt | 所有視窗、系統匣、`GlobalHotkey`、`Recorder` 的公開函式 | — |
| FFmpeg 偵測 | `App::refreshFfmpeg()`（`std::thread`） | `FFmpeg::version()`、`probeEncoders()` | `QMetaObject::invokeMethod` 排隊呼叫＋世代編號（舊結果丟棄）；`std::atomic_bool` 取消 |
| 錄影 | `Recorder::start()`（`std::thread`） | 擷取、合成、寫管線、收尾、GIF 轉檔 | `std::atomic` 的 `m_stop`／`m_elapsedMs`／`m_backend`；結束時排隊呼叫回 UI，在 UI 執行緒 `join()` 後才發出 `finished` |

規則：`Recorder` 與 `App` 的成員只能在 UI 執行緒存取；背景執行緒只透過 atomic 與排隊呼叫溝通。

### 5.2 設定機碼（`HKCU\Software\SAISAI\qScreenRec`）

這些名稱與列舉數值是**跨版本的契約**，改名或改順序會讓使用者升級後設定錯亂。`tst_settings` 的 `persistedKeysAreStable`、`persistedEnumValuesAreStable` 會擋下非預期的變更。

| 機碼 | 型別 | 預設 | 範圍／說明 | 使用者 |
|---|---|---|---|---|
| `record/monitor` | int | -1 | -1＝滑鼠所在螢幕；0 起為 `monitors()` 索引 | APP、UISET、REC |
| `record/monitorMigrated` | bool | — | 1.0.1 遷移旗標（0 → -1 只做一次） | SET |
| `record/format` | int | 0 | 0 MP4、1 MKV、2 GIF | REC、FF、UISET |
| `record/resolution` | int | 0 | 0 原始、1 2160p、2 1440p、3 1080p、4 720p、5 480p | FF、UISET |
| `record/fps` | int | 30 | 5–60（介面只提供 10/15/24/30/60；GIF 最多 15） | REC、FF、UISET |
| `record/quality` | int | 0 | 0 高、1 中、2 低 | FF、UISET |
| `record/drawCursor` | bool | true | | REC、UISET |
| `record/highlightClicks` | bool | false | | REC、UISET |
| `record/durationLimitMin` | int | 0 | 0＝不限，最多 1440 | REC、APP、UISET |
| `record/countdownSec` | int | 3 | 0–10 | APP、UISET |
| `record/outputDir` | string | 影片\qScreenRec | 空字串＝預設 | REC、APP、UISET |
| `record/encoder` | string | "" | ""＝自動（偵測到的第一個） | APP、UISET |
| `watermark/enabled` | bool | false | 文字空白時視為關閉 | REC、UISET |
| `watermark/text` | string | "" | 最多 20 字 | REC、WM、UISET |
| `watermark/position` | int | 3 | 0 左上、1 右上、2 左下、3 右下、4 置中 | WM、UISET |
| `watermark/opacity` | int | 70 | 10–100 | WM、UISET |
| `general/hotkey` | string | `Ctrl+Alt+R` | QKeySequence PortableText | APP、HK、UISET、HELP |
| `general/hotkeyMigrated` | bool | — | 1.0.0 的 Ctrl+Shift+R → Ctrl+Alt+R，只做一次 | SET |
| `general/language` | string | "" | ""＝依系統、`zh_TW`、`en` | APP、UISET、HELP、ABOUT |
| `general/autostart` | bool | false | Store 版不使用 | APP、AS、UISET |
| `general/notifyOnSave` | bool | true | 時間到／磁碟滿／改存預設資料夾時一定通知 | APP、UISET |
| `general/ffmpegPath` | string | "" | ""＝自動尋找（程式旁 → `ffmpeg\` → `ffmpeg\bin\` → PATH） | APP、FF、UISET |

### 5.3 其他檔案與系統資源

| 位置 | 用途 | 模組 |
|---|---|---|
| `%TEMP%\qScreenRec.lock` | 單一執行個體鎖 | MAIN |
| `%TEMP%\qScreenRec_ffmpeg.log` | 最近一次錄影的 ffmpeg 錯誤輸出（錯誤視窗會附最後 600 字） | REC |
| `<儲存資料夾>\.qscreenrec_write_test` | 開始錄影前的寫入測試，立即刪除 | REC |
| `<儲存資料夾>\*.gif.part.mkv`、`*.gif.palette.png` | GIF 轉檔暫存；成功後刪除，失敗時改名保留為 `.mkv` | REC |
| `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\qScreenRec` | 一般版開機啟動，值為 `"<exe>" --minimized` | AS |
| 全域快捷鍵 id `0xB000` 起 | `RegisterHotKey` 識別碼 | HK |

### 5.4 與 ffmpeg.exe 的介面

- 輸入：`-f rawvideo -pix_fmt bgr0 -video_size <擷取寬>x<擷取高> -framerate <fps> -i -`，經 8 MB 匿名管線寫入。
- 縮放：原尺寸 `fast_bilinear`（只轉色彩格式）、縮小 `bilinear`；輸出寬高一律偶數、不放大。
- 編碼器偏好：NVENC → Quick Sync → AMF → Media Foundation → x264 → MPEG-4（不用 libopenh264：專利授權問題）。
- 成功條件：結束代碼 0、沒有寫入失敗、輸出檔存在且大於 0。
- 打包時只能附 LGPL 版（`build.ps1` 會拒絕 `--enable-gpl`／`--enable-nonfree`）。

## 6. 修改影響矩陣

改了左欄的模組，就要跑右邊的自動測試與手動檢查段落（段落代號見 [回歸檢查清單](REGRESSION_CHECKLIST.md)）。**冒煙測試 S 每次都要跑。**

| 修改的模組 | 自動測試（`scripts\test.ps1`） | 要加 `-Integration`？ | 手動檢查段落 |
|---|---|---|---|
| MAIN `main.cpp` | 全部單元（確認能編譯） | | S、GEN、I18N |
| APP `app.*` | 全部單元 | ✔ | S、TRAY、HKY、MON、REC、GEN |
| SET `settings.*` | `tst_settings`、`tst_settingsdialog`，以及用到該欄位的模組測試（見 §5.2「使用者」欄） | 欄位影響錄影時 ✔ | SET、UI＋該欄位相關段落 |
| HK `hotkey.*` | `tst_hotkey` | | HKY、TRAY |
| FF `ffmpeg.*` | `tst_ffmpeg` | ✔ | ENC、REC |
| REC `recorder.*` | `tst_recorder` | ✔ | REC、ENC、WMK、MON、CAP |
| WM `watermark.*` | `tst_watermark` | ✔ | WMK、UI（預覽） |
| LIC `license.*` | `tst_license` | | ABT |
| AS `autostart.*` | `tst_autostart` | | GEN |
| CAP `capturer.*` | `tst_capturer` | ✔ | MON、CAP、TRAY（螢幕選單） |
| DXGI／GDI | `tst_capturer` | ✔ | CAP、REC |
| THEME `theme.*` | 全部單元 | | UI、ABT、HLP、MON（倒數畫面），每個視窗目視一次 |
| UISET `settingsdialog.*` | `tst_settingsdialog`、`tst_hotkeyedit` | | UI、SET、WMK、HKY、ENC |
| UIHK `hotkeyedit.*` | `tst_hotkeyedit`、`tst_settingsdialog` | | HKY |
| ABOUT `aboutdialog.*` | 全部單元 | | ABT |
| HELP `helpdialog.*`、`resources/help/*.html` | 全部單元 | | HLP、ABT（授權頁） |
| FRAME `screenframe.*` | 全部單元 | | MON |
| 翻譯 `i18n/*.ts` | 全部單元 | | I18N |
| 圖示 `resources/icons/` | 全部單元 | | TRAY、ABT、PKG |
| DPI 宣告 `qScreenRec.manifest` | `tst_capturer` | ✔ | MON、CAP、PKG（WACK） |
| 版本號（`CMakeLists.txt` VERSION） | 全部單元 | | ABT、HLP、PKG |
| 建置與打包（`CMakeLists.txt`、`scripts/`、`packaging/`） | 全部（含整合） | ✔ | PKG |

> 判斷不了影響範圍時，就跑 `scripts\test.ps1 -Integration`＋冒煙測試＋所有被改檔案對應的段落。

## 7. 一個模組一個模組優化：建議順序與注意事項

依「效益／風險」排序。每項優化請單獨一個分支／PR，先確認該模組的自動測試全綠，再動手。

| 優先 | 模組 | 建議 | 為什麼 | 動之前先補的測試 |
|---|---|---|---|---|
| 1 | REC | 把 `PipeProcess`、`Canvas`、`quoteArg`、`uniqueFile`、`ensureWritableDir` 從 `recorder.cpp` 的匿名命名空間拆成獨立檔案 | 目前只能靠整合測試間接涵蓋；拆開後可單獨測命令列跳脫（含空白、中文路徑）與檔名規則 | 先跑 `-Integration` 留下基準 |
| 2 | APP | 545 行同時管系統匣、倒數、螢幕選單、設定流程；可拆出 `TrayController`、`CountdownOverlay` | 現在無法單元測試，只能手動跑 TRAY／MON | 拆完後補 `tst_countdown` 之類 |
| 3 | FF | 依 ffmpeg 路徑＋檔案修改時間快取偵測結果 | 每次啟動省 1–5 秒，啟動後立刻按快捷鍵不會遇到「偵測中」 | `tst_ffmpeg` 加快取命中／失效案例 |
| 4 | DXGI／REC | 擷取時直接寫進 Canvas、或用 dirty rects／GPU 縮放 | 目前每格整張複製兩次（擷取 → 桌面緩衝 → 畫布），4K 時 CPU 較高 | 整合測試＋CAP-07 量 CPU |
| 5 | SET | 把每次遷移一個旗標改為「設定版本號」 | 遷移變多時好維護 | `tst_settings` 的遷移案例照用 |
| 6 | UISET | 元件加上 `objectName` | 方便寫 UI 測試（例如 GIF 時畫質反灰） | — |
| 7 | I18N | 檢查 `.ts` 沒有 `unfinished` 的腳本 | 避免新字串漏翻 | — |

## 8. 掃描時發現、尚未修正的問題

以下是讀程式碼時的推論，還沒在電腦上重現；修正前請先依「重現方式」確認，再補一個會失敗的測試或檢查項目。

| # | 模組 | 問題 | 重現方式 | 嚴重度 |
|---|---|---|---|---|
| 1 | APP | 在設定視窗把快捷鍵改成已被佔用的組合並按確定 → 警告視窗按「變更快捷鍵…」時，`showSettings(2)` 會找到正在關閉中（已隱藏、待刪除）的舊設定視窗並對它 `raise()`，看起來沒有反應 | 回歸清單 HKY-05 | 中（使用者以為壞了） |
| 2 | UISET | 在設定視窗改 FFmpeg 路徑、偵測還沒完成就按確定 → 編碼器設定被重設成「自動」（偵測中選單的空白項目被當成選擇） | 改路徑後立刻按確定，再開設定看編碼器 | 低 |
| 3 | UISET／SET | `load()` 接受 5–60 的任何 fps，但設定視窗只有 10/15/24/30/60；值不在清單中時，開設定再按確定會變成 10 | 手動改登錄 `record/fps`＝25 | 低 |
| 4 | UIHK | 允許只用 Shift 的組合（例如 Shift+A）；註冊成全域快捷鍵後會攔截打大寫字母 | 設定 Shift+A 後在記事本打字 | 低（可改成至少要 Ctrl／Alt／Win） |
| 5 | APP／UISET | 在設定視窗改 FFmpeg 路徑後按確定，會再偵測一次（共兩次） | 觀察偵測時間 | 低（效能） |
