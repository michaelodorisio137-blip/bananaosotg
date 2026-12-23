CREATE TABLE sessions(room TEXT PRIMARY KEY, device_hash TEXT NOT NULL, controller_hash TEXT NOT NULL, created INTEGER NOT NULL, last_device INTEGER NOT NULL, last_controller INTEGER NOT NULL DEFAULT 0);
--> statement-breakpoint
CREATE TABLE slots(room TEXT NOT NULL REFERENCES sessions(room) ON DELETE CASCADE, channel TEXT NOT NULL, seq INTEGER NOT NULL, cipher TEXT NOT NULL, changed INTEGER NOT NULL, PRIMARY KEY(room,channel));
--> statement-breakpoint
CREATE INDEX sessions_expiry ON sessions(last_device,last_controller);
--> statement-breakpoint
CREATE TABLE registration_budget(id INTEGER PRIMARY KEY CHECK(id=1), minute INTEGER NOT NULL, count INTEGER NOT NULL);
