# LOG1: whole-flash backup before every flash; release v1.68 files in git

Commit `e8b8b24` on `swarm/log1`, landed on dev at `fec652d` (merge_to_dev.sh). No firmware source change.

## Files
- `tools/flightlog/flightlog.py`: new `backup [--port COMx] [--label NAME] [--from-image FILE] [--out-root DIR]`. It runs one esptool 5.3.0 session, `read-flash 0 ALL` (esptool's `AutoSizeType` accepts `all` and `parse_size_arg` sizes it from the chip), into `docs/data/flight_logs/<YYYY-MM-DD_HHMMSS>[_label]/flash_full.bin` with its SHA-256. It parses the unit's own partition table at 0x8000 (entries `<2sBBII16sI`, magic aa50, MD5 row ebeb, as in gen_esp32part.py) and refuses an erased or corrupt table but keeps the image. It decodes every recorder session into the folder. It dumps NVS with ESP-IDF `nvs_tool.py` (`nvs.txt`, all entries plus integrity check; `nvs.json`, minimal) and writes `config.txt` (every `NVS_KEY_*` from config.h with value and meaning, or `not stored`). It identifies the app from `esp_app_desc_t`, the `vX.YY` FIRMWARE_VERSION string, the image length from a header walk, and a first-N-bytes SHA-256 match against every evidence README (builds/*/README.md and flown_config/*/README.md: v1.65 as flown, v1.66, v1.67, v1.68). It writes `README.md` and `backup.json`, and prints `Backup folder: <path>` at the end. It never writes into an existing folder. When esptool fails it removes the folder it just made, and exits 1. esptool is found from the running Python, else from `C:/Espressif/tools/eim_idf.json` `python`. `decode` and `pull` never overwrite either (next free `_N`), and decoded files are now closed.
- `tools/flightlog/test_flightlog_backup.py` + `tools/flightlog/fixtures/twin_brownout_150_s1.flightlog.head.bin` (53,248 B: the head of T5's `t5_d082/brownout_150_s1.flightlog.bin`; padded with 0xFF to 0x230000 it reproduces the original SHA-256 `24d02661...9956`, checked by the test).
- `firmware/esp32s3_lidaragl/flash_esp32.bat`: backup first, and nothing is flashed if it fails. `--no-backup` needs YES typed. By default it checks the SHA-256 of the 3 released v1.68 files and then runs `esptool write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 LidarAGL.bin`, with no erase. `--build` keeps the idf.py path (DEMO_MODE=0), after the backup. The picker, exit-code propagation and FLASH FAILED message stay. Unknown options exit 2.
- `docs/data/builds/2026-12-17_v1.68/`: bootloader.bin 2ac13cf6..., partition-table.bin 4f192d2e..., LidarAGL.bin d5d466ba... (each hash equal to the README table and verified again from the git blob), plus flash_args. `.gitattributes` has `*.bin binary`.
- Docs: README "Flashing the aircraft unit (back up first)", `docs/bench/FLASH_PROCEDURE.md` steps 1-4 rewritten for backup + bat, `docs/bench/BENCH_SESSION.md` step 0 and step 4, `docs/data/README.md` rows for `builds/2026-12-17_v1.68/` and `flight_logs/`.

## Verification
- Nihil job `20261218-052144-6ad06ce8`: `python tools/flightlog/test_flightlog_backup.py && python tools/flightlog/test_flightlog_tables.py` exited 0 with every check `ok`. Partitions matched partitions.csv (nvs 0x9000/0x6000, phy_init 0xF000/0x1000, factory 0x10000/0x1C0000, flightlog 0x1D0000/0x230000) and the MD5 row was checked. The app matched `v1.65 as flown` by SHA-256 and by version string `v1.65`, with image length 1,097,680. config.txt values were equal to the generated NVS, and demogain read `not stored`. Sessions [(1, 622), (2, 587)] were in summary.txt. An existing folder was refused. A corrupt table was refused with "fails its MD5 check", the image was kept and nothing was decoded. An erased table was refused with "erased".
- Bat dry runs:
  - `flash_esp32.bat COM99`: esptool "Could not open COM99", then "BACKUP FAILED (exit 1) - NOTHING WAS FLASHED", EXIT=1. No folder was left behind and no write was attempted.
  - `--bogus`: EXIT=2.
  - `--no-backup` with "no": EXIT=1.
  - `--no-backup` with YES on COM99: the 3 hashes were ok, then the write failed to open COM99, and the script printed FLASH FAILED with EXIT=2.
  - A copy with a wrong SHA_APP gave "MISMATCH LidarAGL.bin" and NOTHING FLASHED, EXIT=1.

## Not verified (needs the real unit)
- `read-flash 0 ALL` and `write-flash` against the aircraft unit over USB-Serial-JTAG (reset into the bootloader, time for the 4 MB read at -b 460800), and the parsing of esptool's identity lines (MAC, chip type) from a real connect.
- The real NVS content of the unit and the decode of a full ring.
