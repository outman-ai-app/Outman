CREATE TABLE IF NOT EXISTS model_catalog(
  id TEXT PRIMARY KEY,
  doc TEXT NOT NULL
);
INSERT OR IGNORE INTO model_catalog(id,doc) VALUES(
  'codeproxy',
  '{"id":"codeproxy","name":"CodeProxy","baseURL":"https://codeproxy.dev/v1","category":"official","description":"","badge":"","icon":"CP","enabled":true,"sort":10,"version":1}'
);
