# LightAO — Ambient Occlusion Ringan untuk GTA SA & SA-MP

`LightAO` adalah plugin `.asi` native 32-bit yang menambahkan efek **Ambient Occlusion** (bayangan kontak di sudut bangunan, kolong kendaraan, dan sekitar karakter) untuk **GTA San Andreas 1.0 US** dan **SA-MP 0.3DL**.

Dirancang ringan seperti Ambient Occlusion milik NVIDIA Profile Inspector, tetapi berjalan lintas GPU (**AMD, Intel, maupun NVIDIA**) — termasuk GPU terintegrasi seperti AMD Radeon R5 — tanpa mengganti `d3d9.dll` dan tanpa menggelapkan HUD, radar, chat, maupun nametag SA-MP.

---

## Fitur Utama

- **Cukup 1 file (`LightAO.asi`)**: Shader HLSL sudah tertanam di dalam `.asi` dan file konfigurasi `LightAO.ini` dibuat otomatis saat game pertama kali dibuka.
- **Lintas GPU & Ringan**: Membaca hardware depth buffer langsung (`INTZ`, fallback `DF24`) tanpa render ulang objek 3D. Preset bawaan (`Performance`) berjalan di resolusi setengah (half-res) dengan 6 sampel + bilateral blur 2-pass.
- **Aman untuk SA-MP 0.3DL**: Efek diterapkan tepat setelah 3D world selesai digambar dan sebelum HUD, radar, chat, dialog, serta overlay SA-MP. Kompatibel dengan `SilentPatchSA.asi`, `SAMPGraphicRestore.asi`, `NoShadows.asi`, dan `FPSBOOST.asi`.
- **Safe Bypass Otomatis**: Otomatis nonaktif dengan aman (tidak crash) saat Anti-Aliasing (MSAA) in-game aktif, saat Pause Menu terbuka, atau saat Alt-Tab / device reset.
- **Tuning Live di Dalam Game**: Ubah pengaturan di `LightAO.ini` lalu tekan `Shift+F11` tanpa perlu restart game.

---

## Persyaratan

1. **GTA San Andreas versi 1.0 US** (`gta_sa.exe` ukuran ~14,3 MB) dan **SA-MP 0.3DL** (bisa juga untuk Single Player).
2. **ASI Loader** sudah terpasang di folder GTA SA (biasanya sudah otomatis ada jika kamu memakai CLEO, ModLoader, SilentPatch, atau `vorbisHooked.dll`).
3. **Anti-Aliasing di pengaturan GTA SA wajib OFF**:
   - Buka game, masuk ke `Options` -> `Display Setup` -> `Advanced` -> `Anti Aliasing` -> set ke **`OFF`**.
   - DirectX 9 tidak mengizinkan pembacaan hardware depth buffer (`INTZ`) saat MSAA aktif. Jika Anti-Aliasing menyala, `LightAO` otomatis masuk mode Safe Bypass dan tidak menampilkan AO.

---

## Cara Instalasi ke GTA SA / SA-MP

1. **Siapkan file `LightAO.asi`**
   - Unduh `LightAO.asi` dari halaman **Releases** (jika tersedia), atau build sendiri dari source code (lihat bagian [Cara Build dari Source](#cara-build-dari-source)).
2. **Salin ke folder utama GTA SA**
   - Letakkan `LightAO.asi` langsung di folder instalasi GTA SA / SA-MP kamu — sejajar dengan `gta_sa.exe` dan `samp.exe`.
   - Contoh:
     ```text
     D:\SAMP\GTA SA\
     ├── gta_sa.exe
     ├── samp.exe
     ├── LightAO.asi        <-- taruh di sini
     ├── SilentPatchSA.asi
     └── ...
     ```
   - **Jangan** menaruhnya di dalam folder `cleo` atau `modloader`.
3. **Matikan Anti-Aliasing di game**
   - Pastikan `Anti Aliasing = OFF` di menu `Options` -> `Display Setup` -> `Advanced`.
4. **Jalankan SA-MP / GTA SA**
   - Masuk ke server SA-MP seperti biasa. Saat pertama kali dijalankan, mod otomatis membuat dua file di folder GTA SA:
     - `LightAO.ini` (pengaturan kualitas, intensitas, dan hotkey)
     - `LightAO.log` (catatan status GPU, format depth, dan diagnostik)
5. **Cek efek di dalam game**
   - Tekan `F11` di dalam game untuk menyalakan/mematikan AO dan melihat perbedaannya pada sudut bangunan, kolong mobil, dan sekitar karakter.

---

## Hotkey di Dalam Game

Tombol bawaan sengaja menghindari `F1`–`F10` agar tidak bentrok dengan tombol bawaan SA-MP. Semua hotkey bisa diubah atau dimatikan (`None` / `0`) di `LightAO.ini`.

| Hotkey Default | Fungsi |
| --- | --- |
| `F11` | Toggle Ambient Occlusion ON / OFF |
| `Shift + F11` | Reload `LightAO.ini` secara live tanpa restart game |
| `Ctrl + F11` | Siklus **Debug View**: `Off` -> `AoOnly` -> `DepthView` -> `Off` |

---

## Pengaturan `LightAO.ini`

Setelah game dijalankan sekali, kamu bisa membuka `LightAO.ini` dengan Notepad untuk menyesuaikan tampilan dan performa:

```ini
[General]
Enabled=1
; Preset: Performance (half-res, 6 sampel), Balanced (half-res, 10 sampel), Quality (full-res, 12 sampel)
Preset=Performance
; Opsional (hapus tanda ';' untuk override Preset):
; HalfResolution=1
; Samples=6

[AO]
Intensity=1.15
Radius=1.25
Bias=0.045
; Distance Fade dalam meter dunia (otomatis menyesuaikan kabut dan jarak pandang kamera)
FadeStart=60.0
FadeEnd=120.0
BlurSharpness=8.0

[Debug]
; Off, AoOnly, DepthView
DebugView=Off

[Hotkeys]
ToggleKey=F11
ReloadKey=Shift+F11
DebugKey=Ctrl+F11
```

Penjelasan singkat parameter utama:
- **`Preset`**:
  - `Performance` (default): paling ringan untuk GPU terintegrasi / laptop kentang (half-res, 6 sampel).
  - `Balanced`: lebih halus dengan beban sedang (half-res, 10 sampel).
  - `Quality`: paling tajam untuk GPU menengah/tinggi (full-res, 12 sampel).
- **`Intensity`**: Kepekatan bayangan AO (`0.0` sampai `4.0`). Naikkan jika ingin lebih tebal, turunkan jika terlalu gelap.
- **`Radius`**: Jangkauan bayangan dalam meter (`0.1` sampai `10.0`).
- **`Bias`**: Toleransi sudut agar permukaan datar tidak ikut gelap (`0.0` sampai `1.0`).
- **`FadeStart` / `FadeEnd`**: Jarak mulai pudar hingga hilang total dalam meter agar langit dan objek jauh tetap bersih.

Setelah menyimpan `LightAO.ini`, tekan **`Shift + F11`** di dalam game untuk langsung menerapkan perubahan.

---

## Troubleshooting

- **AO tidak muncul di dalam game**:
  1. Buka `LightAO.log` di folder GTA SA.
  2. Jika muncul `In-game MSAA is active`, matikan `Anti Aliasing` di `Display Setup` -> `Advanced` lalu restart game.
  3. Jika file `LightAO.log` tidak tercipta sama sekali, pastikan ASI Loader terpasang dan `LightAO.asi` ada di folder root sejajar `gta_sa.exe`.
- **Ingin memastikan depth buffer terbaca dengan benar**:
  - Tekan `Ctrl + F11` dua kali untuk masuk ke mode `DepthView`. Objek dekat harus tampak gelap dan langit/objek jauh tampak putih. Tekan `Ctrl + F11` sekali lagi untuk kembali ke normal (`Off`).
- **Terjadi reset layar saat Alt-Tab**:
  - `LightAO` otomatis melepas dan membuat ulang resource GPU saat D3D9 `Reset`, kompatibel dengan `SAMPGraphicRestore.asi`.

---

## Cara Build dari Source

Membutuhkan toolchain 32-bit `llvm-mingw` (`i686-w64-mingw32-g++`) di `D:\App\llvm-mingw` (atau sesuaikan path di `build.ps1`):

```powershell
# Compile LightAO.asi dan test harness
powershell -ExecutionPolicy Bypass -File .\build.ps1

# Compile sekaligus salin LightAO.asi ke folder GTA SA induk
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Deploy

# Jalankan automated headless D3D9 & unit test pada GPU lokal
.\build\test_lightao.exe
```
