#include <gtest/gtest.h>
#include "storeforge/db/SqliteDatabase.hpp"
#include "storeforge/db/EmbeddedSql.hpp"
#include "storeforge/repo/SqliteRepositories.hpp"
#include "storeforge/service/BillingService.hpp"
#include "storeforge/domain/StandardCommodity.hpp"
#include "storeforge/domain/PerishableGood.hpp"
#include "storeforge/domain/WarrantyItem.hpp"
#include "storeforge/core/Exceptions.hpp"

using namespace storeforge;

namespace {

std::shared_ptr<db::SqliteDatabase> createInMemoryDb() {
    auto database = std::make_shared<db::SqliteDatabase>(":memory:");
    database->exec(db::kSqliteSchemaSql);
    return database;
}

} // namespace

TEST(SqliteRepoTest, SaveAndFindAllEntities) {
    auto database = createInMemoryDb();
    repo::SqliteVendorRepository vendorRepo(database);
    repo::SqliteItemRepository itemRepo(database);
    repo::SqliteAuditLogRepository auditRepo(database);
    repo::SqliteReceiptRepository receiptRepo(database);

    domain::Vendor vendor(0, "Test Vendor", "test@vendor.com", "555-0100", "123 Main St", true, "Net 15");
    core::VendorId vendorId = vendorRepo.save(vendor);
    ASSERT_GT(vendorId, 0);

    auto foundVendor = vendorRepo.findById(vendorId);
    ASSERT_TRUE(foundVendor.has_value());
    EXPECT_EQ(foundVendor->getName(), "Test Vendor");
    EXPECT_EQ(foundVendor->getContactEmail(), "test@vendor.com");
    EXPECT_EQ(vendorRepo.findActive().size(), 1u);

    domain::StandardCommodity item(0, core::SKU("STD-001"), "Copy Paper", 9.99, 50, 10, core::ItemCategory::General, vendorId);
    core::ItemId itemId = itemRepo.save(item);
    ASSERT_GT(itemId, 0);

    auto foundItem = itemRepo.findById(itemId);
    ASSERT_TRUE(foundItem.has_value());
    EXPECT_EQ((*foundItem)->getSku().value(), "STD-001");
    EXPECT_EQ((*foundItem)->getVendorId(), vendorId);

    domain::InventoryAuditLog log(0, itemId, "STD-001", core::AuditAction::RESTOCK, 50, 0, 50, "Initial", "TEST", core::DateTime::now());
    core::AuditLogId logId = auditRepo.save(log);
    ASSERT_GT(logId, 0);
    EXPECT_EQ(auditRepo.findByItemId(itemId).size(), 1u);

    domain::CustomerReceipt receipt(0, "REC-TEST-1", "Alice", "555-1234", core::PaymentMethod::Cash, core::DateTime::now());
    receipt.addLineItem(domain::ReceiptLineItem(0, 0, itemId, core::SKU("STD-001"), "Copy Paper", 2, 9.99, 0.0, 0.50));
    core::ReceiptId receiptId = receiptRepo.save(receipt);
    ASSERT_GT(receiptId, 0);

    auto foundReceipt = receiptRepo.findById(receiptId);
    ASSERT_TRUE(foundReceipt.has_value());
    EXPECT_EQ(foundReceipt->getReceiptNumber(), "REC-TEST-1");
    ASSERT_EQ(foundReceipt->getLineItems().size(), 1u);
    EXPECT_EQ(foundReceipt->getLineItems()[0].getQuantity(), 2);
}

TEST(SqliteRepoTest, PolymorphicItemRoundTrip) {
    auto database = createInMemoryDb();
    repo::SqliteVendorRepository vendorRepo(database);
    repo::SqliteItemRepository itemRepo(database);

    core::VendorId vendorId = vendorRepo.save(
        domain::Vendor(0, "Poly Vendor", "poly@vendor.com", "555-0199", "100 Way", true, "Net 30"));

    domain::StandardCommodity stdItem(0, core::SKU("POLY-STD"), "Standard", 10.0, 20, 5, core::ItemCategory::General, vendorId);
    domain::PerishableGood periItem(0, core::SKU("POLY-PERI"), "Milk", 4.99, 18, 5, core::ItemCategory::Grocery, vendorId, core::DateTime::now().addDays(1));
    domain::WarrantyItem warItem(0, core::SKU("POLY-WAR"), "Laptop", 999.0, 5, 2, core::ItemCategory::Electronics, vendorId, "SN-12345", 24, 49.99);

    itemRepo.save(stdItem);
    itemRepo.save(periItem);
    itemRepo.save(warItem);

    auto loadedStd = itemRepo.findBySku(core::SKU("POLY-STD"));
    ASSERT_TRUE(loadedStd.has_value());
    EXPECT_EQ((*loadedStd)->getType(), core::ItemType::StandardCommodity);

    auto loadedPeri = itemRepo.findBySku(core::SKU("POLY-PERI"));
    ASSERT_TRUE(loadedPeri.has_value());
    EXPECT_EQ((*loadedPeri)->getType(), core::ItemType::PerishableGood);
    auto* pg = dynamic_cast<domain::PerishableGood*>(loadedPeri->get());
    ASSERT_NE(pg, nullptr);
    EXPECT_NEAR(pg->calculateDiscount(1), 4.99 * 0.50, 0.01);

    auto loadedWar = itemRepo.findBySku(core::SKU("POLY-WAR"));
    ASSERT_TRUE(loadedWar.has_value());
    EXPECT_EQ((*loadedWar)->getType(), core::ItemType::WarrantyItem);
    auto* wi = dynamic_cast<domain::WarrantyItem*>(loadedWar->get());
    ASSERT_NE(wi, nullptr);
    EXPECT_EQ(wi->getSerialNumber(), "SN-12345");
    EXPECT_EQ(wi->getWarrantyPeriodMonths(), 24);
    EXPECT_DOUBLE_EQ(wi->getWarrantyFee(), 49.99);
}

TEST(SqliteRepoTest, CheckoutPersistsAndFailedCheckoutLeavesStockUnchanged) {
    auto database = createInMemoryDb();
    database->exec(db::kSqliteSeedSql);

    repo::SqliteItemRepository itemRepo(database);
    repo::SqliteReceiptRepository receiptRepo(database);
    repo::SqliteAuditLogRepository auditRepo(database);
    service::BillingService billingService(itemRepo, receiptRepo, auditRepo);

    service::CheckoutRequest okReq;
    okReq.customerName = "Demo Visitor";
    okReq.paymentMethod = core::PaymentMethod::Cash;
    okReq.items.push_back({core::SKU("PERI-MLK-01"), 2});

    auto receipt = billingService.checkout(okReq);
    EXPECT_GT(receipt.getId(), 0);
    EXPECT_EQ(receiptRepo.findAll().size(), 1u);

    auto milk = itemRepo.findBySku(core::SKU("PERI-MLK-01"));
    ASSERT_TRUE(milk.has_value());
    EXPECT_EQ((*milk)->getStockQuantity(), 16);

    auto auditLogs = auditRepo.findByItemId((*milk)->getId());
    ASSERT_EQ(auditLogs.size(), 1u);
    EXPECT_EQ(auditLogs[0].getAction(), core::AuditAction::SALE);
    EXPECT_EQ(auditLogs[0].getQuantityDelta(), -2);

    // Failed checkout (oversell 999 laptops) leaves stock unchanged
    service::CheckoutRequest failReq;
    failReq.customerName = "Overseller";
    failReq.items.push_back({core::SKU("ELEC-LPT-01"), 999});

    EXPECT_THROW(billingService.checkout(failReq), core::InsufficientStockException);

    auto laptop = itemRepo.findBySku(core::SKU("ELEC-LPT-01"));
    ASSERT_TRUE(laptop.has_value());
    EXPECT_EQ((*laptop)->getStockQuantity(), 8);
    EXPECT_EQ(receiptRepo.findAll().size(), 1u);
}
