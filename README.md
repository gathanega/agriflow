# AgriFlow 🌱

AgriFlow adalah prototype **smart agriculture** yang menghubungkan ESP32-C6, server FastAPI, Supabase, dan dashboard web. Perangkat memantau sensor lahan dan menjalankan penyiraman otomatis di perangkat, sehingga fungsi dasar tetap berjalan saat koneksi server terputus.

## Arsitektur

```text
ESP32-C6 (sensor + pompa) ── POST ──► FastAPI ──► Supabase
                                      ▲             │
                                      └── dashboard ◄┘
```

## Struktur proyek

- `firmware/esp32c6_smart_agri_device/` — firmware ESP32-C6, sensor, dan pompa otomatis.
- `server/` — API FastAPI, status perangkat, dan konfigurasi service systemd.
- `supabase/schema.sql` — tabel riwayat `agri_logs`.
- `web/` — dashboard statis.

## Menjalankan server

```bash
git clone https://github.com/gathanega/agriflow.git
cd agriflow/server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml
# Isi endpoint Supabase dan API key di config.yaml
uvicorn app:app --host 0.0.0.0 --port 8000
```

Health check tersedia di `/api/health`. Jangan commit `config.yaml`, service key Supabase, API key, atau password Wi-Fi.

## Firmware

Buka `firmware/esp32c6_smart_agri_device/esp32c6_smart_agri_device.ino` di Arduino IDE. Isi SSID, password, URL server, API key, serta `DEVICE_ID` unik. Kalibrasikan nilai sensor `*_MV` sesuai perangkat fisik.

Penyiraman otomatis diproses di ESP32-C6 agar tetap berjalan saat Wi-Fi atau server tidak tersedia.

## Status

Prototype/riset. Threshold sensor, rangkaian pompa, dan aturan penyiraman harus diuji sebelum digunakan di lahan produksi.
