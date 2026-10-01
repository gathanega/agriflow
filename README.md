# AgriFlow - Smart Agriculture (struktur sama seperti GreenFlow)

```
firmware/esp32c6_smart_agri_device/   ESP32-C6: sensor + pompa otomatis, kirim data tiap 5 dtk
server/                               FastAPI: terima data, status live, simpan riwayat
supabase/schema.sql                   tabel agri_logs (riwayat)
web/                                  dashboard (dashboard.html + config.js)
```

Alur: ESP32-C6 -> POST /api/devices/update -> server -> dashboard (GET /api/devices) dan Supabase (riwayat).

## Setup
1. **Supabase**: jalankan `supabase/schema.sql` di SQL Editor.
2. **Server** (VPS / laptop satu jaringan):
   ```
   cd server && python3 -m venv venv && . venv/bin/activate
   pip install -r requirements.txt
   cp config.example.yaml config.yaml   # isi url, service_key, api_key
   uvicorn app:app --host 0.0.0.0 --port 8000
   ```
   Produksi: pakai `agriflow.service` (systemd). Cek: `http://IP_SERVER:8000/api/health`
3. **Firmware**: buka .ino di Arduino IDE (board "ESP32C6 Dev Module"), isi WIFI_SSID, WIFI_PASS,
   SERVER_URL, API_KEY, serta DEVICE_ID/NAME/LOC. Kalibrasi nilai *_MV sensor sesuai alat Anda.
   Satu board = satu DEVICE_ID unik.
4. **Dashboard**: ubah `web/config.js` -> API_BASE ke alamat server, lalu buka `dashboard.html`
   (atau host di Netlify/GitHub Pages). Jika dashboard di HTTPS, server juga harus HTTPS.

## Catatan
- Perangkat dianggap offline bila tidak kirim data > `offline_after_seconds` (default 20 dtk).
- Penyiraman otomatis dijalankan **di ESP32** (tetap jalan walau WiFi/server mati).
- Jangan commit `config.yaml` (berisi service_key).
