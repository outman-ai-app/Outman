-- Only routing information is retained. Credentials stay in the native store.
CREATE TABLE provider_versions (
  provider_id TEXT NOT NULL,
  version INTEGER NOT NULL,
  doc TEXT NOT NULL,
  PRIMARY KEY (provider_id, version)
);
