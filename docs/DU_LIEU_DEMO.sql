BEGIN IMMEDIATE;

INSERT INTO gardens VALUES
    (1, 'Vuon Demo', 'Ca chua', 10, 'Tuoi va bon phan thu cong'),
    (2, 'Vuon Tuoi Tu Dong', 'Dua leo', 24, 'Tuoi theo do am, den chay theo lich'),
    (3, 'Vuon Bao Tri', 'Rau cai', 12, 'Cam bien ngat ket noi, den tat nguon'),
    (4, 'Vuon Moi', 'Xa lach', 6, 'Chua them thiet bi');

CREATE TABLE demo_devices (
    id TEXT PRIMARY KEY,
    type TEXT NOT NULL,
    port INTEGER NOT NULL UNIQUE,
    online INTEGER NOT NULL CHECK (online IN (0, 1))
);

INSERT INTO demo_devices VALUES
    ('S01', 'SENSOR', 17001, 1), ('P01', 'PUMP', 17002, 1),
    ('F01', 'FERT',   17003, 1), ('L01', 'LIGHT', 17004, 1),
    ('S02', 'SENSOR', 17011, 1), ('P02', 'PUMP',  17012, 1),
    ('L02', 'LIGHT',  17013, 1), ('S03', 'SENSOR',17021, 0),
    ('L03', 'LIGHT',  17022, 1);

INSERT INTO garden_devices (garden_id, device_id, type, host, port)
SELECT CASE WHEN port < 17010 THEN 1 WHEN port < 17020 THEN 2 ELSE 3 END,
       id, type, '127.0.0.1', port
FROM demo_devices ORDER BY rowid;

INSERT INTO device_settings
SELECT id, 'password', '1234' FROM demo_devices;

INSERT INTO device_settings VALUES
    ('S01', 'INTERVAL', '1'),
    ('P01', 'SENSOR', '127.0.0.1 17001 1234'),
    ('P01', 'HMIN', '0'), ('P01', 'HMAX', '70'),
    ('P01', 'SCHEDULE', 'NONE'), ('P01', 'VOLUME', '1'),
    ('F01', 'SENSOR', '127.0.0.1 17001 1234'),
    ('F01', 'NMIN', '0'), ('F01', 'PMIN', '0'), ('F01', 'KMIN', '0'),
    ('F01', 'CONC', '6'), ('F01', 'VOLUME', '1'), ('F01', 'NPK_RATIO', '2:1:3'),
    ('L01', 'WATT', '150'), ('L01', 'SCHEDULE', 'NONE'),
    ('S02', 'INTERVAL', '2'),
    ('P02', 'SENSOR', '127.0.0.1 17011 1234'),
    ('P02', 'HMIN', '65'), ('P02', 'HMAX', '75'),
    ('P02', 'SCHEDULE', 'NONE'), ('P02', 'VOLUME', '1.5'),
    ('L02', 'WATT', '220'), ('L02', 'SCHEDULE', '00:00-12:00,12:00-00:00'),
    ('S03', 'INTERVAL', '5'),
    ('L03', 'WATT', '80'), ('L03', 'SCHEDULE', 'NONE'), ('L03', 'POWER', 'OFF');

WITH readings(device_id, seconds_ago, moisture, n, p, k) AS (
    VALUES ('S01', 240, 62.0, 51.0, 51.0, 51.0),
           ('S01', 180, 61.5, 50.8, 50.7, 50.6),
           ('S01', 120, 61.0, 50.5, 50.4, 50.3),
           ('S01',  60, 60.5, 50.3, 50.2, 50.1),
           ('S01',   0, 60.0, 50.0, 50.0, 50.0),
           ('S02', 480, 63.0, 48.8, 56.8, 44.8),
           ('S02', 360, 62.5, 48.6, 56.6, 44.6),
           ('S02', 240, 62.0, 48.4, 56.4, 44.4),
           ('S02', 120, 61.5, 48.2, 56.2, 44.2),
           ('S02',   0, 60.0, 48.0, 56.0, 44.0),
           ('S03',3600, 54.0, 43.0, 45.0, 46.0)
)
INSERT INTO sensor_samples
SELECT device_id, CAST(strftime('%s', 'now') AS INTEGER) - seconds_ago, moisture, n, p, k
FROM readings;

INSERT INTO metadata VALUES('demo_ready', '1');
COMMIT;
