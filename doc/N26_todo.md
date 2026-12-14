# N26 待辦

還沒做的事、還沒驗證的事，與已知、暫不處理的問題。完成的項目寫進對應的設計文件（N2、N4、N24、N25 等）並從這裡刪除；已完成步驟的紀錄、實作筆記與 review 的處理經過移到 [N26_archive](N26_archive.md)。

## 尚未驗證

- **MSVC ARM64 建置**（Windows on ARM）：程式已避開 x86 專屬的 cpuid、FPCR 改用 `_ReadStatusReg` / `_WriteStatusReg`，但沒有 ARM64 工具組，尚未實際編譯。
- **Linux 即時排程**：處理執行緒拿到 `SCHED_FIFO` 時，由它建立的執行緒（濾波器設計、`parallel_for`、無縫換軌預備）會先回到 `SCHED_OTHER`。需要有即時權限（`RLIMIT_RTPRIO` / `CAP_SYS_NICE`）的 Linux 實際確認。
- **macOS universal 建置的 arm64 部分**：在 Intel Mac 上建置成功（x86_64 有 AVX2 核心、arm64 沒有），但 arm64 只由 CI（macOS 14 原生）執行過，沒有執行過 universal 二進位檔的 arm64 部分。
- **較舊的 FFmpeg**：pkg-config 建置驗證過 FFmpeg 6.1（Ubuntu 24.04，CI）、8.0、8.1；Debian 12 套件庫的 FFmpeg 5.1 未測試。
- **Windows 上的小項目**：
  - 本分支與 `main` 的效能比較（`parallel_for` 的 worker 優先權在 Windows 改成三級，原本照抄建立者的確切值），用最重的設定比較 underrun 數與設計時間。
  - `decode-test --md5`（內建 MD5，取代 BCrypt）與 `main` 的結果逐檔比對。
  - 含中文、emoji 的實際檔名播放（孤立 surrogate 已有單元測試）。
  - 超過 260 字元的實際檔名播放：長路徑已有單元測試（`platform::long_path`、超過 260 字元的 WAV 逐位元解碼、DSF 開啟並播放，N25「長路徑」）；實機播放（使用者的 SACD rip，262 字元的 DSF）待確認。
- **8 階 DSD64 的最佳化 NTF 在實機上**（N19）：處理鏈中量測與單元測試都通過。
  - [x] DoP 實機播放（2026-10-22，Audiobyte USB Driver 1.0.62，WASAPI 獨佔，`0f96912`）：48 kHz / 96 kHz 24-bit FLAC 各 20 s，131072 taps、double-double，176.4 kHz DoP → DSD64；underrun 0、event timeout 0、clipped 0，聽感正常。
  - [ ] 原生 DSD（ASIO）播放。
  - [ ] 類比量測確認 40 – 100 kHz 的超音波噪聲。
- **只有 16 bit 的 DAC（R21，#87）**：Core Audio 輸出回報實體格式的位元數（`valid_bits` 16），量化級抖動到 16 bit、DoP 不可用（N24「樣本格式」）。只以單元測試確認；有這種 DAC 時在 Mac 上跑 CLI 獨佔播 24-bit 與 16-bit 檔、dsd 核心各一次，確認 log、原因與 DAC 收到的格式。

## 待辦

### Linux ALSA 輸出（暫緩，N25 步驟 6）

- [ ] ALSA 輸出：`hw:`（獨佔、bit-perfect、DoP）與 `default`（共享，經 PipeWire / Pulse）；`libasound` 在建置時可有可無。
- [ ] double-double 的 `WorkerPool` worker 優先權：步驟 0（見 [N26_archive](N26_archive.md)）起 worker 替處理執行緒工作時已經進入 `RealtimeHelperScope`（Linux 為 `SCHED_FIFO`，見下方實作筆記）；還要在有即時權限的 Linux 上確認兩核心的機器不會被 FIFO 的 worker 佔滿（處理鏈比即時慢時）。

### macOS MIKU 的 Unix socket 來源（B，暫緩，N25 步驟 5）

接口已保留（`live_connect` / `live_disconnect`、C API `dc_live_socket`，目前一律回傳失敗，N2、N4）。要補做時：路徑在 MIKU 給模組的 `host.liveSocket`；資料是交錯的 float32 立體聲、沒有標頭、可能在任何位元組切開（一個 frame 會跨兩次 `recv`）；`live-relay.js` 會重啟（MIKU 0.5 s 後再開），要自動重連；讀得慢的連線會被丟區塊（積壓超過 1 MB）；取樣率由 MIKU 呼叫 engine 的 `setLiveRate(rate)` 告知（網頁要求 48 kHz，`tap` 訊息回報實際值）；Mac 外殼要回報 `supportsLive = true`，MIKU 才會走這條路。

### macOS 的小項目（N25 步驟 7 留下的）

- 外殼 `probeDevice(null)` 在停止後的頭 1–3 秒會讀到內建輸出（獨佔時 macOS 把系統輸出移走，放掉後才移回）：可改成沿用最後一次播放的裝置，或在外殼裡也套用 core 的「剛放掉的系統輸出」規則。只影響顯示：core 開裝置時已套用該規則，停止後馬上播下一首仍送到 DAC。只有 macOS 有這個現象（Windows 的 WASAPI 獨佔不會更改預設輸出，ASIO 與預設裝置無關）。暫緩：等 MIKU 介面內的整合測試（7d）時，真的看到顯示閃一下再處理。`verify/miku_shell.js` 偶爾在停止後讀到 88.2 kHz 也是同一件事（查過，不是 bug）：外殼的 `stop()` 送出就不等回覆，0.5 s 後的 probe 讀到的是還沒關完的裝置。helper 的 `stop` 平常 0.84 s（USB DAC 在 IO 運轉中改回取樣率約 0.83 s，內建輸出約 0.33 s）。如果剛送了要換取樣率的 `apply` 就馬上 stop，stop 要 1.7 s：從時間看，是 stop 等那次重開先把排隊的聲音放完、淡出（`restart()` 的 drain，約 0.7 s），再加上還原取樣率的 0.84 s。最後取樣率都正確還原、hog 也放掉（每 10 ms 監看確認）。
- 跳轉後的開頭（觀察，之後）：跳轉時鏈先 `reset()`，所以跳轉點之後約半個濾波器長度的輸出只用到跳轉點之後的樣本（濾波器前面的歷史是零）。原本就是如此，只是以前前面多了一段無聲延遲（`fix-track-end-tail` 之後開頭直接是音樂）。如果之後在大 taps 下跳轉聽到喀聲，可以在跳轉後加一個短的淡入（與重開裝置的 20 ms 淡入相同）。

## 已知問題（暫不處理）

- **EQ 開著但沒有任何頻帶時的手動前級**（N17）：Daphne 的 EQ 要有至少一段才會開啟（`make_peq_params` 的 `p->enabled` 需要有 section），所以 EQ 開著、手動前級、卻沒有任何啟用的頻帶時，Daphne 不套用前級；MIKU 自己的核心（`Dsp.cs` 的 `DspGraph.Build`）會套用。兩者不同，之後決定是否對齊（MIKU 送 `eq.enabled` 時也要求至少一個頻帶）。
- **短環形緩衝的第一次 underrun**（PR #85，N4「環形緩衝的填入量」）：檔案播放的環只填約 150 ms（一個讀取區塊 + 一個裝置緩衝），第一次 underrun 一定會斷音一次，之後才改用整個環（約 0.5 s）。需要在較慢的電腦、很長的濾波器（例如 131072 taps 以上的升頻）與 DSD 路徑（dsd 核心、DSD 轉 PCM）上實際量測，再決定是否要對這些情況一開始就維持 0.5 s。
- **外部模組的閒置回報**（N29）：`External::is_identity()` 在 `set_params()` 收到新參數時就回報閒置（bypass 或什麼都沒開），模組還在切換或淡出時，報告會短暫顯示沒有 DSP（MIKU 的 DSP 標示提早熄滅、bit-perfect 提早出現）。可以比照 `Peq` 等區塊，淡出結束才回報閒置。
- **已發行的外部模組改用 `prodsp.h`**（N29）：MIKU Pro DSP / De-Asspy 目前各自定義介面結構。應改為 include 共用的 `dsp/include/daphne/dsp/prodsp.h`，函式型別才與主程式呼叫的完全相同（UBSan 的 function 檢查）；位元組排列已由 `tests/test_external.cpp` 的排列測試保證與舊版相容，改用之後不需要重新協調 ABI。
- **Vorbis 的搜尋偶爾不精確**：Linux 上 20 秒的 Vorbis 檔隨機 seek 300 次後讀 4096 frames，與整檔解碼比對有 3 次不同（main 與預讀相同，其他格式 0 次）。原因未查（FFmpeg 解碼器提前 4096 frames 起解，見 N2）。
- **處理執行緒的 sleep 輪詢**（環滿時 2 ms、排空時 5 ms、等待裝置的迴圈）：之後改成事件等待。
- **8 階 DSD64 的迴路重置**（N19）：沒有頻寬限制的過載直接送進調變器時，新的表比原本的表容易重置迴路（約 1.5 – 2 倍）：停在限幅器天花板的 40 Hz 方波 3 秒重置 410 次（原本 2 – 3 次）；4 倍滿刻度方波在 440 Hz、1 kHz（44.1 kHz 輸入）重置 526 – 1599 次（原本 0 次），50 / 100 Hz 兩者都會重置（原本約 1200 – 1300 次，新表約 2100 次）。處理鏈的升頻濾波器與限幅器讓這種輸入不會出現，處理鏈中的測試都是 0 次；若之後有不經升頻濾波器與限幅器的輸入路徑，要重新檢查。

## MIKU 擴充（`src/Daphne.Extension`，暫緩）

- **裝置失效（0x88890004，AUDCLNT_E_DEVICE_INVALIDATED）**：設定中的裝置不在（例如 DAC 關機）時，MIKU 自己的核心會退回預設裝置，Daphne 只回報錯誤。改成退回預設裝置，或顯示看得懂的訊息。
- **播放路徑卡片**：
  - 加上 ReplayGain 的狀態（目前是否套用、增益多少）。
  - DSD 直送時，DSP 區加一列說明（直送不經任何處理）。
- **設定頁**：不升頻時也顯示「濾波器暫存」那一列（目前只在升頻或轉 DSD 時出現）。
