## 變更內容

<!-- 做了什麼、為什麼 -->

## 影響的模組

<!-- 依 docs/ARCHITECTURE.md §6「修改影響矩陣」填寫，例如：REC、FF -->

## 回歸檢查（docs/REGRESSION_CHECKLIST.md）

- [ ] `scripts\test.ps1` 全部通過
- [ ] 動到 REC／CAP／DXGI／GDI／FF／WM、DPI 宣告或建置設定時：`scripts\test.ps1 -Integration` 全部通過
- [ ] 冒煙測試 S-01～S-07 通過
- [ ] 影響矩陣列出的手動段落：<!-- 例如 REC-03、REC-04、ENC-03 -->
- [ ] 已新增或更新對應的自動測試／檢查項目
- [ ] 新增模組或設定欄位時，已更新 docs/ARCHITECTURE.md 與 `tst_settings` 的機碼清單

未測項目與原因：

測試環境（Windows 版本、螢幕配置、GPU／編碼器、ffmpeg 版本）：
