-- PostgreSQL. Run in an existing database.
CREATE TABLE IF NOT EXISTS outman_model_providers (
    id VARCHAR(64) PRIMARY KEY CHECK (id ~ '^[a-z0-9][a-z0-9_-]*$'),
    name VARCHAR(100) NOT NULL,
    base_url VARCHAR(500) NOT NULL CHECK (base_url LIKE 'https://%'),
    category VARCHAR(16) NOT NULL CHECK (category IN ('official','partner','common','coding')),
    description VARCHAR(300) NOT NULL DEFAULT '',
    badge VARCHAR(40) NOT NULL DEFAULT '',
    icon VARCHAR(8) NOT NULL DEFAULT '',
    enabled BOOLEAN NOT NULL DEFAULT TRUE,
    sort_order INTEGER NOT NULL DEFAULT 100,
    version INTEGER NOT NULL DEFAULT 1 CHECK (version > 0)
);

-- Keep all administrator edits, including disabled records.
INSERT INTO outman_model_providers (id, name, base_url, category, icon, sort_order)
VALUES ('codeproxy', 'CodeProxy', 'https://codeproxy.dev/v1', 'official', 'CP', 10)
ON CONFLICT (id) DO NOTHING;
