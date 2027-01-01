# LightAO — Ambient Occlusion Ringan untuk GTA SA & SA-MP

Mod Ambient Occlusion ringan (`.asi`) untuk **GTA San Andreas 1.0 US** dan **SA-MP 0.3DL**. Berjalan lintas GPU (**AMD, Intel, NVIDIA**), tidak mengganti `d3d9.dll`, dan tidak menggelapkan HUD, radar, maupun chat SA-MP.

## Download

Unduh `LightAO.asi` di halaman Releases:
**https://github.com/Infansyahh/AO---Ambient-Occlussion-SA-MP/releases/latest**

## Persyaratan

- GTA San Andreas **1.0 US** + SA-MP 0.3DL (atau Single Player)
- **ASI Loader** sudah terpasang (otomatis ada jika sudah memakai CLEO / ModLoader / SilentPatch / `vorbisHooked.dll`)
- **Anti-Aliasing = OFF** di `Options -> Display Setup -> Advanced`

## Cara Instalasi

1. Unduh `LightAO.asi` dari halaman [Releases](https://github.com/Infansyahh/AO---Ambient-Occlussion-SA-MP/releases/latest).
2. Salin `LightAO.asi` ke **folder utama GTA SA** (sejajar dengan `gta_sa.exe` dan `samp.exe`). Jangan ditaruh di folder `cleo` atau `modloader`.
3. Pastikan **Anti-Aliasing = OFF** di pengaturan grafis GTA SA.
4. Jalankan SA-MP / GTA SA. File `LightAO.ini` dan `LightAO.log` akan dibuat otomatis.

## Hotkey di Dalam Game

| Tombol | Fungsi |
| --- | --- |
| `F11` | Nyalakan / matikan AO |
| `Shift + F11` | Reload `LightAO.ini` tanpa restart game |
| `Ctrl + F11` | Debug View (`Off` / `AoOnly` / `DepthView`) |

## Pengaturan (`LightAO.ini`)

Buka `LightAO.ini` untuk mengubah preset atau kekuatan bayangan, lalu tekan `Shift + F11` di dalam game:

- `Preset=Performance` (default, paling ringan), `Balanced`, atau `Quality`
- `Intensity=1.15` (kepekatan bayangan)
- `Radius=1.25` (jangkauan bayangan dalam meter)
- `FadeStart=60.0` / `FadeEnd=120.0` (jarak pudar agar langit dan objek jauh tetap bersih)

## Troubleshooting

- **AO tidak muncul**: cek `LightAO.log`. Pastikan `Anti-Aliasing` sudah `OFF` di Display Settings GTA SA.
- **Cek apakah depth buffer terbaca**: tekan `Ctrl + F11` dua kali (`DepthView`). Jika objek dekat gelap dan langit putih, depth buffer aktif normal. Tekan `Ctrl + F11` lagi untuk kembali normal.
