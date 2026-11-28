-- ============================================================================
-- StoreForge SQLite Demo Seed Data
-- Matches seedInitialDemoData() in src/main.cpp with relative expiry dates
-- ============================================================================

INSERT INTO vendors (id, name, contact_email, phone_number, address, is_active, payment_terms) VALUES
(1, 'FreshFarms Agro Ltd', 'orders@freshfarms.com', '+1-800-555-0199', '45 Agri Way, CA', 1, 'Net 15'),
(2, 'Apex Tech Electronics', 'supply@apextech.io', '+1-888-555-4321', '101 Silicon Valley, CA', 1, 'Net 30'),
(3, 'Evergreen Essentials Co', 'sales@evergreen.com', '+1-800-555-7788', '12 Industrial Blvd, TX', 1, 'Net 30');

INSERT INTO items (id, sku, name, description, base_price, stock_quantity, reorder_threshold, category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee) VALUES
(1, 'COMM-PAP-01', 'Multi-purpose Copy Paper', '', 7.99, 120, 25, 'General', 3, 'STANDARD', NULL, NULL, 0, 0.00),
(2, 'COMM-PEN-02', 'Gel Pen 12-Pack Black', '', 12.50, 45, 10, 'General', 3, 'STANDARD', NULL, NULL, 0, 0.00),
(3, 'PERI-MLK-01', 'Organic Whole Milk 1 Gal', '', 4.99, 18, 5, 'Grocery', 1, 'PERISHABLE', date('now', '+1 day'), NULL, 0, 0.00),
(4, 'PERI-EGG-02', 'Free-Range Large Eggs 12ct', '', 5.49, 32, 10, 'Grocery', 1, 'PERISHABLE', date('now', '+14 days'), NULL, 0, 0.00),
(5, 'PERI-BRD-03', 'Artisan Sourdough Loaf', '', 3.89, 4, 10, 'Grocery', 1, 'PERISHABLE', date('now', '+3 days'), NULL, 0, 0.00),
(6, 'ELEC-LPT-01', 'ForgePro 15-inch Laptop', '', 1199.99, 8, 3, 'Electronics', 2, 'WARRANTY', NULL, 'SN-FP15-998822', 24, 49.99),
(7, 'ELEC-MOU-02', 'ErgoFit Wireless Mouse', '', 49.99, 35, 8, 'Electronics', 2, 'WARRANTY', NULL, 'SN-EF-554411', 12, 5.00);
