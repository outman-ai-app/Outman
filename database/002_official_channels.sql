-- Run after CREATE TABLE and before inserting the initial catalog rows.
ALTER TABLE outman_model_providers
  DROP CONSTRAINT IF EXISTS outman_model_providers_category_check,
  ADD CONSTRAINT outman_model_providers_category_check
    CHECK (category IN ('official','partner','common','coding'));

-- Only migrate the original seed. Preserve subsequent administrator edits.
UPDATE outman_model_providers
   SET category = 'official', version = version + 1
 WHERE id = 'codeproxy' AND base_url = 'https://codeproxy.dev/v1'
   AND category = 'common' AND version = 1;
