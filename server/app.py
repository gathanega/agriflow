"""
AgriFlow server (FastAPI) - pola sama seperti GreenFlow.

  ESP32-C6 --POST /api/devices/update--> server --> (memori: status live)
                                                `-> Supabase `agri_logs` (riwayat)
  Dashboard --GET /api/devices--> status live semua perangkat
  Dashboard --GET /api/devices/{id}/history--> riwayat dari Supabase
"""
from __future__ import annotations

import logging
import time
from typing import Optional

import yaml
from fastapi import FastAPI, Header, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel
from supabase import Client, create_client

logging.basicConfig(level=logging.INFO)
log = logging.getLogger("agriflow")

with open("config.yaml", "r") as f:
    CONFIG = yaml.safe_load(f)

app = FastAPI(title="AgriFlow Server")
app.add_middleware(
    CORSMiddleware,
    allow_origins=CONFIG.get("cors_origins", ["*"]),
    allow_methods=["GET", "POST"],
    allow_headers=["*"],
)

supabase: Client = create_client(CONFIG["supabase"]["url"], CONFIG["supabase"]["service_key"])

OFFLINE_AFTER = CONFIG.get("offline_after_seconds", 20)
LOG_INTERVAL = CONFIG.get("log_interval_seconds", 60)

# status terbaru per perangkat (live). Perangkat terdaftar dimulai sebagai offline.
DEVICES: dict[str, dict] = {}
LAST_LOGGED: dict[str, dict] = {}   # {id: {"t": epoch, "pump": bool}}

for d in CONFIG.get("devices", []):
    DEVICES[d["id"]] = {"id": d["id"], "name": d["name"], "loc": d["loc"],
                        "soil": 0, "water": 0, "batt": 0, "batt_v": 0,
                        "pump": False, "rssi": None, "uptime": 0, "last_seen": 0}


class DeviceUpdate(BaseModel):
    id: str
    name: Optional[str] = None
    loc: Optional[str] = None
    soil: float
    water: float
    batt: float
    batt_v: Optional[float] = None
    pump: bool = False
    rssi: Optional[int] = None
    uptime: Optional[int] = None


def check_key(x_api_key: Optional[str]):
    key = CONFIG.get("api_key")
    if key and x_api_key != key:
        raise HTTPException(401, "API key salah")


def maybe_log(dev: dict):
    """Simpan ke Supabase tiap LOG_INTERVAL detik, atau segera saat status pompa berubah."""
    now = time.time()
    last = LAST_LOGGED.get(dev["id"])
    if last and now - last["t"] < LOG_INTERVAL and last["pump"] == dev["pump"]:
        return
    LAST_LOGGED[dev["id"]] = {"t": now, "pump": dev["pump"]}
    row = {"device_id": dev["id"], "name": dev["name"], "location": dev["loc"],
           "soil_pct": dev["soil"], "water_pct": dev["water"], "batt_pct": dev["batt"],
           "batt_volt": dev["batt_v"], "pump_on": dev["pump"], "rssi": dev["rssi"]}
    try:
        supabase.table("agri_logs").insert(row).execute()
    except Exception as e:
        log.error("gagal tulis ke Supabase: %s", e)


@app.post("/api/devices/update")
async def device_update(u: DeviceUpdate, x_api_key: Optional[str] = Header(default=None)):
    check_key(x_api_key)
    old = DEVICES.get(u.id, {})
    dev = {"id": u.id,
           "name": u.name or old.get("name", u.id),
           "loc": u.loc or old.get("loc", "-"),
           "soil": u.soil, "water": u.water, "batt": u.batt,
           "batt_v": u.batt_v or 0, "pump": u.pump, "rssi": u.rssi,
           "uptime": u.uptime or 0, "last_seen": time.time()}
    DEVICES[u.id] = dev
    maybe_log(dev)
    log.info("[%s] soil=%.0f%% air=%.0f%% bat=%.0f%% pompa=%s",
             u.id, u.soil, u.water, u.batt, "ON" if u.pump else "OFF")
    return {"ok": True}


@app.get("/api/devices")
async def list_devices():
    now = time.time()
    out = []
    for d in DEVICES.values():
        online = d["last_seen"] > 0 and now - d["last_seen"] <= OFFLINE_AFTER
        out.append({**d, "online": online,
                    "age_seconds": round(now - d["last_seen"]) if d["last_seen"] else None})
    return {"devices": out}


@app.get("/api/devices/{device_id}/history")
async def history(device_id: str, hours: int = 24):
    hours = max(1, min(hours, 168))
    since = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - hours * 3600))
    res = (supabase.table("agri_logs").select("created_at,soil_pct,water_pct,batt_pct,pump_on")
           .eq("device_id", device_id).gte("created_at", since)
           .order("created_at").limit(2000).execute())
    return {"device_id": device_id, "rows": res.data}


@app.get("/api/health")
async def health():
    return {"ok": True, "devices": list(DEVICES.keys())}
