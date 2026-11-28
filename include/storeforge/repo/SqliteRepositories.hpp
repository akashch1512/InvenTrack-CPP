#pragma once

#include <memory>
#include "storeforge/db/SqliteDatabase.hpp"
#include "storeforge/repo/IItemRepository.hpp"
#include "storeforge/repo/IVendorRepository.hpp"
#include "storeforge/repo/IReceiptRepository.hpp"
#include "storeforge/repo/IAuditLogRepository.hpp"

namespace storeforge::repo {

class SqliteItemRepository : public IItemRepository {
public:
    explicit SqliteItemRepository(std::shared_ptr<db::SqliteDatabase> db);

    std::optional<std::unique_ptr<domain::Item>> findById(core::ItemId id) override;
    std::optional<std::unique_ptr<domain::Item>> findBySku(const core::SKU& sku) override;
    std::vector<std::unique_ptr<domain::Item>> findAll() override;
    std::vector<std::unique_ptr<domain::Item>> findByCategory(core::ItemCategory category) override;
    std::vector<std::unique_ptr<domain::Item>> findLowStock() override;

    core::ItemId save(const domain::Item& item) override;
    void update(const domain::Item& item) override;
    bool remove(core::ItemId id) override;
    void updateStock(core::ItemId id, int newStock) override;

private:
    std::shared_ptr<db::SqliteDatabase> db_;
    std::unique_ptr<domain::Item> mapRowToItem(const db::SqliteStatement& stmt) const;
};

class SqliteVendorRepository : public IVendorRepository {
public:
    explicit SqliteVendorRepository(std::shared_ptr<db::SqliteDatabase> db);

    std::optional<domain::Vendor> findById(core::VendorId id) override;
    std::vector<domain::Vendor> findAll() override;
    std::vector<domain::Vendor> findActive() override;

    core::VendorId save(const domain::Vendor& vendor) override;
    void update(const domain::Vendor& vendor) override;
    bool remove(core::VendorId id) override;

private:
    std::shared_ptr<db::SqliteDatabase> db_;
    domain::Vendor mapRowToVendor(const db::SqliteStatement& stmt) const;
};

class SqliteReceiptRepository : public IReceiptRepository {
public:
    explicit SqliteReceiptRepository(std::shared_ptr<db::SqliteDatabase> db);

    std::optional<domain::CustomerReceipt> findById(core::ReceiptId id) override;
    std::optional<domain::CustomerReceipt> findByReceiptNumber(const std::string& receiptNumber) override;
    std::vector<domain::CustomerReceipt> findAll() override;
    std::vector<domain::CustomerReceipt> findByDateRange(const core::DateTime& start, const core::DateTime& end) override;

    core::ReceiptId save(const domain::CustomerReceipt& receipt) override;

private:
    std::shared_ptr<db::SqliteDatabase> db_;
    domain::CustomerReceipt mapRowToReceipt(const db::SqliteStatement& stmt) const;
    void loadLineItems(domain::CustomerReceipt& receipt) const;
};

class SqliteAuditLogRepository : public IAuditLogRepository {
public:
    explicit SqliteAuditLogRepository(std::shared_ptr<db::SqliteDatabase> db);

    core::AuditLogId save(const domain::InventoryAuditLog& log) override;
    std::vector<domain::InventoryAuditLog> findByItemId(core::ItemId itemId) override;
    std::vector<domain::InventoryAuditLog> findAll(size_t limit = 100) override;

private:
    std::shared_ptr<db::SqliteDatabase> db_;
    domain::InventoryAuditLog mapRowToAuditLog(const db::SqliteStatement& stmt) const;
};

} // namespace storeforge::repo
