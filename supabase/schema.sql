-- Jalankan sekali di Supabase: SQL Editor -> New query -> paste -> Run.
create table if not exists agri_logs (
  id          bigint generated always as identity primary key,
  created_at  timestamptz not null default now(),
  device_id   text not null,
  name        text,
  location    text,
  soil_pct    real,      -- kelembaban tanah 0-100
  water_pct   real,      -- level air tangki 0-100
  batt_pct    real,      -- baterai 0-100
  batt_volt   real,
  pump_on     boolean,
  rssi        integer
);
create index if not exists agri_logs_created_at_idx on agri_logs (created_at desc);
create index if not exists agri_logs_device_idx on agri_logs (device_id, created_at desc);

-- Dashboard (anon key) hanya boleh membaca; tulis hanya dari server (service_role).
alter table agri_logs enable row level security;
create policy "public read access" on agri_logs for select to anon using (true);
