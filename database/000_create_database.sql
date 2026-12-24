-- Connect to postgres. Only run when outman does not exist, outside a transaction.
CREATE DATABASE outman WITH TEMPLATE template0 ENCODING 'UTF8';
