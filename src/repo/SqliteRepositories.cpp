#include "storeforge/repo/SqliteRepositories.hpp"
#include "storeforge/core/Exceptions.hpp"
#include "storeforge/domain/StandardCommodity.hpp"
#include "storeforge/domain/PerishableGood.hpp"
#include "storeforge/domain/WarrantyItem.hpp"

namespace storeforge::repo {

// =================== SqliteItemRepository ===================

SqliteItemRepository::SqliteItemRepository(std::shared_ptr<db::SqliteDatabase> db)
    : db_(std::move(db)) {}

std::unique_ptr<domain::Item> SqliteItemRepository::mapRowToItem(const db::SqliteStatement& stmt) const {
    core::ItemId id = stmt.columnInt64(0);
    core::SKU sku(stmt.columnText(1));
    std::string name = stmt.columnText(2);
    std::string desc = stmt.isNull(3) ? "" : stmt.columnText(3);
    double price = stmt.columnDouble(4);
    int stock = stmt.columnInt(5);
    int threshold = stmt.columnInt(6);
    core::ItemCategory category = core::stringToCategory(stmt.columnText(7));
    core::VendorId vendorId = stmt.isNull(8) ? 0 : stmt.columnInt64(8);
    std::string typeStr = stmt.columnText(9);

    std::unique_ptr<domain::Item> item;

    if (typeStr == "PERISHABLE") {
        std::string expStr = stmt.isNull(10) ? core::DateTime::now().toDateString() : stmt.columnText(10);
        item = std::make_unique<domain::PerishableGood>(
            id, sku, name, price, stock, threshold, category, vendorId, core::DateTime::fromDateString(expStr)
        );
    } else if (typeStr == "WARRANTY") {
        std::string serial = stmt.isNull(11) ? "UNKNOWN-SN" : stmt.columnText(11);
        int months = stmt.isNull(12) ? 12 : stmt.columnInt(12);
        double fee = stmt.isNull(13) ? 0.0 : stmt.columnDouble(13);
        item = std::make_unique<domain::WarrantyItem>(
            id, sku, name, price, stock, threshold, category, vendorId, serial, months, fee
        );
    } else {
        item = std::make_unique<domain::StandardCommodity>(
            id, sku, name, price, stock, threshold, category, vendorId
        );
    }

    item->setDescription(desc);
    return item;
}

std::optional<std::unique_ptr<domain::Item>> SqliteItemRepository::findById(core::ItemId id) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee "
        "FROM items WHERE id = ?1");
    stmt.bindInt64(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return mapRowToItem(stmt);
}

std::optional<std::unique_ptr<domain::Item>> SqliteItemRepository::findBySku(const core::SKU& sku) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee "
        "FROM items WHERE sku = ?1");
    stmt.bindText(1, sku.value());
    if (!stmt.step()) {
        return std::nullopt;
    }
    return mapRowToItem(stmt);
}

std::vector<std::unique_ptr<domain::Item>> SqliteItemRepository::findAll() {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee "
        "FROM items ORDER BY id ASC");
    std::vector<std::unique_ptr<domain::Item>> items;
    while (stmt.step()) {
        items.push_back(mapRowToItem(stmt));
    }
    return items;
}

std::vector<std::unique_ptr<domain::Item>> SqliteItemRepository::findByCategory(core::ItemCategory category) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee "
        "FROM items WHERE category = ?1 ORDER BY id ASC");
    stmt.bindText(1, core::categoryToString(category));
    std::vector<std::unique_ptr<domain::Item>> items;
    while (stmt.step()) {
        items.push_back(mapRowToItem(stmt));
    }
    return items;
}

std::vector<std::unique_ptr<domain::Item>> SqliteItemRepository::findLowStock() {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee "
        "FROM items WHERE stock_quantity <= reorder_threshold ORDER BY stock_quantity ASC");
    std::vector<std::unique_ptr<domain::Item>> items;
    while (stmt.step()) {
        items.push_back(mapRowToItem(stmt));
    }
    return items;
}

core::ItemId SqliteItemRepository::save(const domain::Item& item) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    std::string itemType = core::itemTypeToString(item.getType());

    auto stmt = db_->prepare(
        "INSERT INTO items (sku, name, description, base_price, stock_quantity, reorder_threshold, "
        "category, vendor_id, item_type, expiry_date, serial_number, warranty_months, warranty_fee) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13)");

    stmt.bindText(1, item.getSku().value());
    stmt.bindText(2, item.getName());
    stmt.bindText(3, item.getDescription());
    stmt.bindDouble(4, item.getBasePrice());
    stmt.bindInt(5, item.getStockQuantity());
    stmt.bindInt(6, item.getReorderThreshold());
    stmt.bindText(7, core::categoryToString(item.getCategory()));
    if (item.getVendorId() > 0) {
        stmt.bindInt64(8, item.getVendorId());
    } else {
        stmt.bindNull(8);
    }
    stmt.bindText(9, itemType);

    if (item.getType() == core::ItemType::PerishableGood) {
        const auto& pg = dynamic_cast<const domain::PerishableGood&>(item);
        stmt.bindText(10, pg.getExpirationDate().toDateString());
        stmt.bindNull(11);
        stmt.bindInt(12, 0);
        stmt.bindDouble(13, 0.0);
    } else if (item.getType() == core::ItemType::WarrantyItem) {
        const auto& wi = dynamic_cast<const domain::WarrantyItem&>(item);
        stmt.bindNull(10);
        stmt.bindText(11, wi.getSerialNumber());
        stmt.bindInt(12, wi.getWarrantyPeriodMonths());
        stmt.bindDouble(13, wi.getWarrantyFee());
    } else {
        stmt.bindNull(10);
        stmt.bindNull(11);
        stmt.bindInt(12, 0);
        stmt.bindDouble(13, 0.0);
    }

    stmt.step();
    return db_->lastInsertRowId();
}

void SqliteItemRepository::update(const domain::Item& item) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "UPDATE items SET sku = ?1, name = ?2, description = ?3, base_price = ?4, "
        "stock_quantity = ?5, reorder_threshold = ?6, category = ?7, vendor_id = ?8, "
        "updated_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now') WHERE id = ?9");
    stmt.bindText(1, item.getSku().value());
    stmt.bindText(2, item.getName());
    stmt.bindText(3, item.getDescription());
    stmt.bindDouble(4, item.getBasePrice());
    stmt.bindInt(5, item.getStockQuantity());
    stmt.bindInt(6, item.getReorderThreshold());
    stmt.bindText(7, core::categoryToString(item.getCategory()));
    if (item.getVendorId() > 0) {
        stmt.bindInt64(8, item.getVendorId());
    } else {
        stmt.bindNull(8);
    }
    stmt.bindInt64(9, item.getId());
    stmt.step();
}

bool SqliteItemRepository::remove(core::ItemId id) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare("DELETE FROM items WHERE id = ?1");
    stmt.bindInt64(1, id);
    stmt.step();
    return db_->changes() > 0;
}

void SqliteItemRepository::updateStock(core::ItemId id, int newStock) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "UPDATE items SET stock_quantity = ?1, "
        "updated_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now') WHERE id = ?2");
    stmt.bindInt(1, newStock);
    stmt.bindInt64(2, id);
    stmt.step();
}

// =================== SqliteVendorRepository ===================

SqliteVendorRepository::SqliteVendorRepository(std::shared_ptr<db::SqliteDatabase> db)
    : db_(std::move(db)) {}

domain::Vendor SqliteVendorRepository::mapRowToVendor(const db::SqliteStatement& stmt) const {
    return domain::Vendor(
        stmt.columnInt64(0),
        stmt.columnText(1),
        stmt.columnText(2),
        stmt.isNull(3) ? "" : stmt.columnText(3),
        stmt.isNull(4) ? "" : stmt.columnText(4),
        stmt.columnInt(5) != 0,
        stmt.isNull(6) ? "Net 30" : stmt.columnText(6)
    );
}

std::optional<domain::Vendor> SqliteVendorRepository::findById(core::VendorId id) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, name, contact_email, phone_number, address, is_active, payment_terms "
        "FROM vendors WHERE id = ?1");
    stmt.bindInt64(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return mapRowToVendor(stmt);
}

std::vector<domain::Vendor> SqliteVendorRepository::findAll() {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, name, contact_email, phone_number, address, is_active, payment_terms "
        "FROM vendors ORDER BY id ASC");
    std::vector<domain::Vendor> vendors;
    while (stmt.step()) {
        vendors.push_back(mapRowToVendor(stmt));
    }
    return vendors;
}

std::vector<domain::Vendor> SqliteVendorRepository::findActive() {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, name, contact_email, phone_number, address, is_active, payment_terms "
        "FROM vendors WHERE is_active = 1 ORDER BY id ASC");
    std::vector<domain::Vendor> vendors;
    while (stmt.step()) {
        vendors.push_back(mapRowToVendor(stmt));
    }
    return vendors;
}

core::VendorId SqliteVendorRepository::save(const domain::Vendor& vendor) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "INSERT INTO vendors (name, contact_email, phone_number, address, is_active, payment_terms) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6)");
    stmt.bindText(1, vendor.getName());
    stmt.bindText(2, vendor.getContactEmail());
    stmt.bindText(3, vendor.getPhoneNumber());
    stmt.bindText(4, vendor.getAddress());
    stmt.bindInt(5, vendor.isActive() ? 1 : 0);
    stmt.bindText(6, vendor.getPaymentTerms());
    stmt.step();
    return db_->lastInsertRowId();
}

void SqliteVendorRepository::update(const domain::Vendor& vendor) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "UPDATE vendors SET name = ?1, contact_email = ?2, phone_number = ?3, "
        "address = ?4, is_active = ?5, payment_terms = ?6 WHERE id = ?7");
    stmt.bindText(1, vendor.getName());
    stmt.bindText(2, vendor.getContactEmail());
    stmt.bindText(3, vendor.getPhoneNumber());
    stmt.bindText(4, vendor.getAddress());
    stmt.bindInt(5, vendor.isActive() ? 1 : 0);
    stmt.bindText(6, vendor.getPaymentTerms());
    stmt.bindInt64(7, vendor.getId());
    stmt.step();
}

bool SqliteVendorRepository::remove(core::VendorId id) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare("DELETE FROM vendors WHERE id = ?1");
    stmt.bindInt64(1, id);
    stmt.step();
    return db_->changes() > 0;
}

// =================== SqliteReceiptRepository ===================

SqliteReceiptRepository::SqliteReceiptRepository(std::shared_ptr<db::SqliteDatabase> db)
    : db_(std::move(db)) {}

domain::CustomerReceipt SqliteReceiptRepository::mapRowToReceipt(const db::SqliteStatement& stmt) const {
    core::ReceiptId id = stmt.columnInt64(0);
    std::string num = stmt.columnText(1);
    std::string cname = stmt.columnText(2);
    std::string cphone = stmt.isNull(3) ? "" : stmt.columnText(3);
    core::PaymentMethod method = core::stringToPaymentMethod(stmt.columnText(4));
    std::string createdAtStr = stmt.columnText(5);

    return domain::CustomerReceipt(id, num, cname, cphone, method, core::DateTime::fromIsoString(createdAtStr));
}

void SqliteReceiptRepository::loadLineItems(domain::CustomerReceipt& receipt) const {
    auto lineStmt = db_->prepare(
        "SELECT id, receipt_id, item_id, sku, item_name, quantity, unit_base_price, discount_per_unit, tax_per_unit "
        "FROM receipt_line_items WHERE receipt_id = ?1 ORDER BY id ASC");
    lineStmt.bindInt64(1, receipt.getId());

    while (lineStmt.step()) {
        domain::ReceiptLineItem line(
            lineStmt.columnInt64(0),
            lineStmt.columnInt64(1),
            lineStmt.columnInt64(2),
            core::SKU(lineStmt.columnText(3)),
            lineStmt.columnText(4),
            lineStmt.columnInt(5),
            lineStmt.columnDouble(6),
            lineStmt.columnDouble(7),
            lineStmt.columnDouble(8)
        );
        receipt.addLineItem(line);
    }
}

std::optional<domain::CustomerReceipt> SqliteReceiptRepository::findById(core::ReceiptId id) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, receipt_number, customer_name, customer_phone, payment_method, created_at "
        "FROM customer_receipts WHERE id = ?1");
    stmt.bindInt64(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    auto receipt = mapRowToReceipt(stmt);
    loadLineItems(receipt);
    return receipt;
}

std::optional<domain::CustomerReceipt> SqliteReceiptRepository::findByReceiptNumber(const std::string& receiptNumber) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, receipt_number, customer_name, customer_phone, payment_method, created_at "
        "FROM customer_receipts WHERE receipt_number = ?1");
    stmt.bindText(1, receiptNumber);
    if (!stmt.step()) {
        return std::nullopt;
    }
    auto receipt = mapRowToReceipt(stmt);
    loadLineItems(receipt);
    return receipt;
}

std::vector<domain::CustomerReceipt> SqliteReceiptRepository::findAll() {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, receipt_number, customer_name, customer_phone, payment_method, created_at "
        "FROM customer_receipts ORDER BY id DESC");
    std::vector<domain::CustomerReceipt> receipts;
    while (stmt.step()) {
        receipts.push_back(mapRowToReceipt(stmt));
    }
    for (auto& receipt : receipts) {
        loadLineItems(receipt);
    }
    return receipts;
}

std::vector<domain::CustomerReceipt> SqliteReceiptRepository::findByDateRange(const core::DateTime& start, const core::DateTime& end) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, receipt_number, customer_name, customer_phone, payment_method, created_at "
        "FROM customer_receipts WHERE created_at >= ?1 AND created_at <= ?2 ORDER BY id DESC");
    stmt.bindText(1, start.toIsoString());
    stmt.bindText(2, end.toIsoString());
    std::vector<domain::CustomerReceipt> receipts;
    while (stmt.step()) {
        receipts.push_back(mapRowToReceipt(stmt));
    }
    for (auto& receipt : receipts) {
        loadLineItems(receipt);
    }
    return receipts;
}

core::ReceiptId SqliteReceiptRepository::save(const domain::CustomerReceipt& receipt) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    db_->begin();
    try {
        auto stmt = db_->prepare(
            "INSERT INTO customer_receipts (receipt_number, customer_name, customer_phone, payment_method, "
            "subtotal, total_discount, total_tax, grand_total, created_at) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)");
        stmt.bindText(1, receipt.getReceiptNumber());
        stmt.bindText(2, receipt.getCustomerName());
        stmt.bindText(3, receipt.getCustomerPhone());
        stmt.bindText(4, core::paymentMethodToString(receipt.getPaymentMethod()));
        stmt.bindDouble(5, receipt.getSubtotal());
        stmt.bindDouble(6, receipt.getTotalDiscount());
        stmt.bindDouble(7, receipt.getTotalTax());
        stmt.bindDouble(8, receipt.getGrandTotal());
        stmt.bindText(9, receipt.getCreatedAt().toIsoString());
        stmt.step();

        core::ReceiptId receiptId = db_->lastInsertRowId();

        auto lineStmt = db_->prepare(
            "INSERT INTO receipt_line_items (receipt_id, item_id, sku, item_name, quantity, "
            "unit_base_price, discount_per_unit, tax_per_unit, line_total) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)");

        for (const auto& line : receipt.getLineItems()) {
            lineStmt.reset();
            lineStmt.bindInt64(1, receiptId);
            lineStmt.bindInt64(2, line.getItemId());
            lineStmt.bindText(3, line.getSku().value());
            lineStmt.bindText(4, line.getItemName());
            lineStmt.bindInt(5, line.getQuantity());
            lineStmt.bindDouble(6, line.getUnitBasePrice());
            lineStmt.bindDouble(7, line.getDiscountPerUnit());
            lineStmt.bindDouble(8, line.getTaxPerUnit());
            lineStmt.bindDouble(9, line.getLineTotal());
            lineStmt.step();
        }

        db_->commit();
        return receiptId;
    } catch (...) {
        db_->rollback();
        throw;
    }
}

// =================== SqliteAuditLogRepository ===================

SqliteAuditLogRepository::SqliteAuditLogRepository(std::shared_ptr<db::SqliteDatabase> db)
    : db_(std::move(db)) {}

domain::InventoryAuditLog SqliteAuditLogRepository::mapRowToAuditLog(const db::SqliteStatement& stmt) const {
    return domain::InventoryAuditLog(
        stmt.columnInt64(0),
        stmt.columnInt64(1),
        stmt.columnText(2),
        core::stringToAuditAction(stmt.columnText(3)),
        stmt.columnInt(4),
        stmt.columnInt(5),
        stmt.columnInt(6),
        stmt.isNull(7) ? "" : stmt.columnText(7),
        stmt.columnText(8),
        core::DateTime::fromIsoString(stmt.columnText(9))
    );
}

core::AuditLogId SqliteAuditLogRepository::save(const domain::InventoryAuditLog& log) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "INSERT INTO inventory_audit_logs (item_id, item_sku, action, quantity_delta, previous_quantity, "
        "new_quantity, reason, operator_id, created_at) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)");
    stmt.bindInt64(1, log.getItemId());
    stmt.bindText(2, log.getItemSku());
    stmt.bindText(3, core::auditActionToString(log.getAction()));
    stmt.bindInt(4, log.getQuantityDelta());
    stmt.bindInt(5, log.getPreviousQuantity());
    stmt.bindInt(6, log.getNewQuantity());
    stmt.bindText(7, log.getReason());
    stmt.bindText(8, log.getOperatorId());
    stmt.bindText(9, log.getTimestamp().toIsoString());
    stmt.step();
    return db_->lastInsertRowId();
}

std::vector<domain::InventoryAuditLog> SqliteAuditLogRepository::findByItemId(core::ItemId itemId) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, item_id, item_sku, action, quantity_delta, previous_quantity, new_quantity, "
        "reason, operator_id, created_at "
        "FROM inventory_audit_logs WHERE item_id = ?1 ORDER BY id DESC");
    stmt.bindInt64(1, itemId);
    std::vector<domain::InventoryAuditLog> logs;
    while (stmt.step()) {
        logs.push_back(mapRowToAuditLog(stmt));
    }
    return logs;
}

std::vector<domain::InventoryAuditLog> SqliteAuditLogRepository::findAll(size_t limit) {
    std::lock_guard<std::recursive_mutex> lock(db_->mutex());
    auto stmt = db_->prepare(
        "SELECT id, item_id, item_sku, action, quantity_delta, previous_quantity, new_quantity, "
        "reason, operator_id, created_at "
        "FROM inventory_audit_logs ORDER BY id DESC LIMIT ?1");
    stmt.bindInt64(1, static_cast<int64_t>(limit));
    std::vector<domain::InventoryAuditLog> logs;
    while (stmt.step()) {
        logs.push_back(mapRowToAuditLog(stmt));
    }
    return logs;
}

} // namespace storeforge::repo
