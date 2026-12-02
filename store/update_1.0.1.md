# qScreenRec 1.0.1 更新送審說明

1.0.0 已上架 Microsoft Store，1.0.1 以「更新提交」送出。只有下面標示的欄位要改，其他欄位都沿用 1.0.0 的內容。

## 要上傳的套件
`dist\qScreenRec_1.0.1.0_x64.msix`（約 79 MB，不需自行簽章）

- Identity 與 Publisher 和 1.0.0 相同，版本 1.0.1.0
- DisplayName：qScreenRec 螢幕畫面錄製
- 2026-12-02 在開發機雙螢幕環境（1920×1080 主螢幕＋3440×1440 延伸螢幕）測試通過

## 步驟
1. Partner Center → 應用程式和遊戲 → qScreenRec 螢幕畫面錄製 → 「更新」，建立新的提交。
2. 「套件」：上傳 1.0.1.0 的 msix。不用刪除 1.0.0.0 的套件，Store 會發佈版本號最高的套件。
3. 「商店清單」→ 中文（台灣）與 English (United States) 各自貼上下方的「此版本的新功能」。
   - 「描述」與「產品功能」裡多螢幕那一項也可以換成 listing 檔的新文字（選填）。
4. 「送審說明」可加一句（選填）：
   > Version 1.0.1 records the monitor under the mouse pointer by default and adds a "Screen to record" tray submenu. No new capabilities or permissions.
5. 按「提交至 Store」。審核期間 1.0.0 會繼續正常上架。

## 此版本的新功能（中文）
```
• 多螢幕：預設改為錄製按下快捷鍵時滑鼠所在的螢幕
• 倒數時以橘色外框標出要錄製的螢幕
• 系統匣新增「錄製螢幕」選單，可快速切換
• 修正部分中文訊息顯示錯誤
```

## What's new in this version (English)
```
• Multi-monitor: records the screen under the mouse pointer by default
• An orange border marks the screen to be recorded during the countdown
• New "Screen to record" tray menu for quick switching
• Fixed some garbled Chinese messages
```

## 不需要變動的項目
- 隱私權原則：內容不變（不連網、不蒐集資料），網址不用改
- 年齡分級、定價與可用性、屬性、系統需求：沿用
- 截圖：沿用即可（新功能只在倒數時出現外框，現有截圖仍正確）
- runFullTrust 說明：沿用，沒有新增權限
