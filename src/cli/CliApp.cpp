#include "storeforge/cli/CliApp.hpp"
#include "storeforge/cli/TablePrinter.hpp"
#include "storeforge/core/Exceptions.hpp"
#include "storeforge/domain/StandardCommodity.hpp"
#include "storeforge/domain/PerishableGood.hpp"
#include "storeforge/domain/WarrantyItem.hpp"
#include <cctype>
#include <cmath>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

namespace storeforge::cli {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool readLine(std::istream& in, std::string& outLine) {
    if (!std::getline(in, outLine)) {
        return false;
    }
    outLine = trim(outLine);
    return true;
}

std::optional<int> parseInt(const std::string& s) {
    if (s.empty()) {
        return std::nullopt;
    }
    try {
        size_t pos = 0;
        int val = std::stoi(s, &pos, 10);
        if (pos != s.size()) {
            return std::nullopt;
        }
        return val;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<int64_t> parseInt64(const std::string& s) {
    if (s.empty()) {
        return std::nullopt;
    }
    try {
        size_t pos = 0;
        long long val = std::stoll(s, &pos, 10);
        if (pos != s.size()) {
            return std::nullopt;
        }
        return static_cast<int64_t>(val);
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<double> parseDouble(const std::string& s) {
    if (s.empty()) {
        return std::nullopt;
    }
    try {
        size_t pos = 0;
        double val = std::stod(s, &pos);
        if (pos != s.size() || !std::isfinite(val)) {
            return std::nullopt;
        }
        return val;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<int> promptInt(std::istream& in, std::ostream& out, const std::string& prompt,
                             int minVal, int maxVal, std::optional<int> defaultVal = std::nullopt) {
    while (true) {
        out << prompt;
        std::string line;
        if (!readLine(in, line)) {
            return std::nullopt;
        }
        if (line.empty() && defaultVal.has_value()) {
            return defaultVal;
        }
        auto val = parseInt(line);
        if (val.has_value() && *val >= minVal && *val <= maxVal) {
            return val;
        }
        out << TablePrinter::red("Invalid input. Enter a whole number between " +
                                 std::to_string(minVal) + " and " + std::to_string(maxVal) + ".\n");
    }
}

std::optional<int64_t> promptInt64(std::istream& in, std::ostream& out, const std::string& prompt,
                                 int64_t minVal, std::optional<int64_t> defaultVal = std::nullopt) {
    while (true) {
        out << prompt;
        std::string line;
        if (!readLine(in, line)) {
            return std::nullopt;
        }
        if (line.empty() && defaultVal.has_value()) {
            return defaultVal;
        }
        auto val = parseInt64(line);
        if (val.has_value() && *val >= minVal) {
            return val;
        }
        out << TablePrinter::red("Invalid input. Enter a number >= " + std::to_string(minVal) + ".\n");
    }
}

std::optional<double> promptDouble(std::istream& in, std::ostream& out, const std::string& prompt,
                                   double minVal, std::optional<double> defaultVal = std::nullopt) {
    while (true) {
        out << prompt;
        std::string line;
        if (!readLine(in, line)) {
            return std::nullopt;
        }
        if (line.empty() && defaultVal.has_value()) {
            return defaultVal;
        }
        auto val = parseDouble(line);
        if (val.has_value() && *val >= minVal) {
            return val;
        }
        out << TablePrinter::red("Invalid amount. Enter a number >= 0.\n");
    }
}

std::optional<std::string> promptNonEmpty(std::istream& in, std::ostream& out, const std::string& prompt) {
    while (true) {
        out << prompt;
        std::string line;
        if (!readLine(in, line)) {
            return std::nullopt;
        }
        if (!line.empty()) {
            return line;
        }
        out << TablePrinter::red("Value cannot be empty.\n");
    }
}

} // namespace

CliApp::CliApp(std::shared_ptr<service::InventoryService> inventoryService,
               std::shared_ptr<service::BillingService> billingService,
               std::shared_ptr<service::AnalyticsService> analyticsService,
               std::shared_ptr<repo::IVendorRepository> vendorRepo)
    : inventoryService_(std::move(inventoryService)),
      billingService_(std::move(billingService)),
      analyticsService_(std::move(analyticsService)),
      vendorRepo_(std::move(vendorRepo)) {}

void CliApp::displayBanner(std::ostream& out) const {
    out << "\n"
        << TablePrinter::cyan("=======================================================================\n")
        << TablePrinter::bold("   STOREFORGE  -  Enterprise Retail Inventory & POS Billing System   \n")
        << TablePrinter::dim("     InvenTrack · SQLite session · data resets when you close the tab  \n")
        << TablePrinter::cyan("=======================================================================\n\n");
}

void CliApp::displayMainMenu(std::ostream& out) const {
    out << TablePrinter::bold("--- Main Menu ---\n")
        << "  " << TablePrinter::yellow("1") << " Inventory   "
        << TablePrinter::yellow("2") << " New sale (POS)   "
        << TablePrinter::yellow("3") << " Restock   "
        << TablePrinter::yellow("4") << " Write-off\n"
        << "  " << TablePrinter::yellow("5") << " Add item    "
        << TablePrinter::yellow("6") << " Vendors          "
        << TablePrinter::yellow("7") << " Add vendor "
        << TablePrinter::yellow("8") << " Analytics\n"
        << "  " << TablePrinter::yellow("9") << " Audit log   "
        << TablePrinter::yellow("h") << " Help             "
        << TablePrinter::yellow("0") << " Exit\n";
}

void CliApp::handleListInventory(std::ostream& out) const {
    auto items = inventoryService_->getAllItems();
    out << "\n" << TablePrinter::bold(">> Current Inventory Catalog (") << items.size() << " products):\n";

    TablePrinter table;
    table.addColumn("ID", 4, Alignment::Right);
    table.addColumn("SKU", 12, Alignment::Left);
    table.addColumn("Product Name", 24, Alignment::Left);
    table.addColumn("Type", 12, Alignment::Center);
    table.addColumn("Category", 14, Alignment::Left);
    table.addColumn("Base Price", 10, Alignment::Right);
    table.addColumn("Stock", 8, Alignment::Right);
    table.addColumn("Status", 12, Alignment::Center);

    for (const auto& item : items) {
        std::string status;
        if (!item->isSellable()) {
            status = TablePrinter::red("EXPIRED/UNSELL");
        } else if (item->isLowStock()) {
            status = TablePrinter::yellow("LOW STOCK");
        } else {
            status = TablePrinter::green("IN STOCK");
        }

        table.addRow({
            std::to_string(item->getId()),
            item->getSku().value(),
            item->getName(),
            core::itemTypeToString(item->getType()),
            core::categoryToString(item->getCategory()),
            core::Money::format(item->getBasePrice()),
            std::to_string(item->getStockQuantity()),
            status
        });
    }

    table.print(out);
}

void CliApp::printReceipt(const domain::CustomerReceipt& receipt, std::ostream& out) const {
    out << "\n"
        << TablePrinter::cyan("=======================================================================\n")
        << TablePrinter::bold("                     CUSTOMER INVOICE & RECEIPT                       \n")
        << TablePrinter::cyan("=======================================================================\n")
        << "  Receipt Number: " << TablePrinter::bold(receipt.getReceiptNumber()) << "\n"
        << "  Customer Name : " << receipt.getCustomerName() << "\n"
        << "  Payment Method: " << core::paymentMethodToString(receipt.getPaymentMethod()) << "\n"
        << "  Timestamp     : " << receipt.getCreatedAt().toDisplayString() << "\n"
        << "-----------------------------------------------------------------------\n";

    TablePrinter table;
    table.addColumn("SKU", 12, Alignment::Left);
    table.addColumn("Item Name", 24, Alignment::Left);
    table.addColumn("Qty", 5, Alignment::Right);
    table.addColumn("Unit Price", 10, Alignment::Right);
    table.addColumn("Discount", 10, Alignment::Right);
    table.addColumn("Tax", 10, Alignment::Right);
    table.addColumn("Total", 10, Alignment::Right);

    for (const auto& line : receipt.getLineItems()) {
        table.addRow({
            line.getSku().value(),
            line.getItemName(),
            std::to_string(line.getQuantity()),
            core::Money::format(line.getUnitBasePrice()),
            core::Money::format(line.getTotalDiscount()),
            core::Money::format(line.getTotalTax()),
            core::Money::format(line.getLineTotal())
        });
    }

    table.print(out);

    out << "-----------------------------------------------------------------------\n"
        << "  Subtotal (Gross)  : " << core::Money::format(receipt.getSubtotal()) << "\n"
        << "  Total Discounts   : " << TablePrinter::green("-" + core::Money::format(receipt.getTotalDiscount())) << "\n"
        << "  Total Tax (VAT)   : " << core::Money::format(receipt.getTotalTax()) << "\n"
        << "  GRAND TOTAL DUE   : " << TablePrinter::bold(TablePrinter::green(core::Money::format(receipt.getGrandTotal()))) << "\n"
        << TablePrinter::cyan("=======================================================================\n")
        << "       Thank you for choosing StoreForge Retail Systems!              \n"
        << TablePrinter::cyan("=======================================================================\n\n");
}

void CliApp::handlePosBilling(std::istream& in, std::ostream& out) {
    out << "\n" << TablePrinter::bold(">> Point of Sale (POS) Checkout Terminal\n");
    service::CheckoutRequest request;
    request.operatorId = "POS-TERMINAL-01";

    out << "Enter Customer Name [Walk-in Customer]: ";
    std::string custName;
    if (!readLine(in, custName)) {
        return;
    }
    if (!custName.empty()) {
        request.customerName = custName;
    }

    out << "Enter Customer Phone (optional): ";
    std::string custPhone;
    if (!readLine(in, custPhone)) {
        return;
    }
    request.customerPhone = custPhone;

    out << "\n--- Add Cart Items (type 'DONE' when finished) ---\n";
    while (true) {
        out << "Enter SKU (or 'DONE'): ";
        std::string skuInput;
        if (!readLine(in, skuInput)) {
            return;
        }
        if (skuInput == "DONE" || skuInput == "done") {
            break;
        }
        if (skuInput.empty()) {
            out << TablePrinter::red("SKU cannot be empty. Type 'DONE' to finish.\n");
            continue;
        }

        auto itemOpt = inventoryService_->getItemBySku(core::SKU(skuInput));
        if (!itemOpt.has_value()) {
            out << TablePrinter::red("Error: Product with SKU '" + skuInput + "' not found.\n");
            continue;
        }

        const auto& item = *itemOpt.value();
        out << "Found: " << item.getName() << " | Available Stock: " << item.getStockQuantity()
            << " | Price: " << core::Money::format(item.getBasePrice()) << "\n";

        if (!item.isSellable()) {
            out << TablePrinter::red("Warning: Item is marked UNSELLABLE (expired or out of stock).\n");
        }

        auto qty = promptInt(in, out, "Enter Quantity to purchase: ", 1, 1000000);
        if (!qty.has_value()) {
            return;
        }

        request.items.push_back({core::SKU(skuInput), *qty});
        out << TablePrinter::green("Added " + std::to_string(*qty) + "x " + item.getName() + " to cart.\n");
    }

    if (request.items.empty()) {
        out << TablePrinter::yellow("Cart is empty. Transaction cancelled.\n");
        return;
    }

    auto pChoice = promptInt(
        in, out,
        "\nSelect Payment Method (1=Cash, 2=Credit Card, 3=Debit Card, 4=UPI/Digital) [1]: ",
        1, 4, 1);
    if (!pChoice.has_value()) {
        return;
    }

    if (*pChoice == 2) request.paymentMethod = core::PaymentMethod::CreditCard;
    else if (*pChoice == 3) request.paymentMethod = core::PaymentMethod::DebitCard;
    else if (*pChoice == 4) request.paymentMethod = core::PaymentMethod::UPI_Digital;
    else request.paymentMethod = core::PaymentMethod::Cash;

    out << "\nExecuting atomic POS transaction...\n";
    try {
        auto receipt = billingService_->checkout(request);
        out << TablePrinter::green(">> Transaction Committed Successfully!\n");
        printReceipt(receipt, out);
    } catch (const core::StoreForgeException& ex) {
        out << TablePrinter::red(">> Checkout Aborted! Reason: " + std::string(ex.what()) + "\n");
        out << TablePrinter::yellow(">> Stock levels preserved via transactional rollback.\n");
    }
}

void CliApp::handleRestock(std::istream& in, std::ostream& out) {
    out << "\n" << TablePrinter::bold(">> Inventory Restock\n");
    auto id = promptInt64(in, out, "Enter Item ID: ", 1);
    if (!id.has_value()) {
        return;
    }

    auto qty = promptInt(in, out, "Enter Quantity to add: ", 1, 1000000);
    if (!qty.has_value()) {
        return;
    }

    out << "Enter Reason [Vendor Delivery Replenishment]: ";
    std::string reason;
    if (!readLine(in, reason)) {
        return;
    }
    if (reason.empty()) {
        reason = "Vendor Delivery Replenishment";
    }

    try {
        inventoryService_->restock(*id, *qty, reason, "MANAGER-01");
        out << TablePrinter::green(">> Successfully restocked " + std::to_string(*qty) +
                                   " units for Item ID " + std::to_string(*id) + ".\n");
    } catch (const std::exception& e) {
        out << TablePrinter::red(">> Restock failed: " + std::string(e.what()) + "\n");
    }
}

void CliApp::handleWriteOff(std::istream& in, std::ostream& out) {
    out << "\n" << TablePrinter::bold(">> Stock Write-Off (Damage / Spoilage / Expiry)\n");
    auto id = promptInt64(in, out, "Enter Item ID: ", 1);
    if (!id.has_value()) {
        return;
    }

    auto qty = promptInt(in, out, "Enter Quantity to write off: ", 1, 1000000);
    if (!qty.has_value()) {
        return;
    }

    out << "Enter Reason [Damaged Goods Write-off]: ";
    std::string reason;
    if (!readLine(in, reason)) {
        return;
    }
    if (reason.empty()) {
        reason = "Damaged Goods Write-off";
    }

    try {
        inventoryService_->writeOff(*id, *qty, reason, "AUDITOR-01");
        out << TablePrinter::green(">> Successfully wrote off " + std::to_string(*qty) +
                                   " units for Item ID " + std::to_string(*id) + ".\n");
    } catch (const std::exception& e) {
        out << TablePrinter::red(">> Write-off failed: " + std::string(e.what()) + "\n");
    }
}

void CliApp::handleAddItem(std::istream& in, std::ostream& out) {
    out << "\n" << TablePrinter::bold(">> Add New Inventory Item\n");

    auto typeChoice = promptInt(in, out, "Item Type (1=Standard, 2=Perishable, 3=Warranty): ", 1, 3);
    if (!typeChoice.has_value()) {
        return;
    }

    auto skuStr = promptNonEmpty(in, out, "SKU (e.g. COMM-BOX-03): ");
    if (!skuStr.has_value()) {
        return;
    }

    auto name = promptNonEmpty(in, out, "Product Name: ");
    if (!name.has_value()) {
        return;
    }

    auto price = promptDouble(in, out, "Base Price: ", 0.0);
    if (!price.has_value()) {
        return;
    }

    auto stock = promptInt(in, out, "Initial Stock Quantity: ", 0, 1000000);
    if (!stock.has_value()) {
        return;
    }

    auto threshold = promptInt(in, out, "Reorder Threshold [5]: ", 0, 1000000, 5);
    if (!threshold.has_value()) {
        return;
    }

    auto catChoice = promptInt(
        in, out,
        "Category (1=Grocery, 2=Electronics, 3=Apparel, 4=Home & Kitchen, 5=Healthcare, 6=Automotive, 7=General) [7]: ",
        1, 7, 7);
    if (!catChoice.has_value()) {
        return;
    }

    core::ItemCategory category = core::ItemCategory::General;
    switch (*catChoice) {
        case 1: category = core::ItemCategory::Grocery; break;
        case 2: category = core::ItemCategory::Electronics; break;
        case 3: category = core::ItemCategory::Apparel; break;
        case 4: category = core::ItemCategory::HomeAndKitchen; break;
        case 5: category = core::ItemCategory::Healthcare; break;
        case 6: category = core::ItemCategory::Automotive; break;
        default: category = core::ItemCategory::General; break;
    }

    auto vendorId = promptInt64(in, out, "Vendor ID (0 for none) [0]: ", 0, 0);
    if (!vendorId.has_value()) {
        return;
    }

    try {
        std::unique_ptr<domain::Item> newItem;
        if (*typeChoice == 2) {
            auto expDateStr = promptNonEmpty(in, out, "Expiry Date (YYYY-MM-DD): ");
            if (!expDateStr.has_value()) {
                return;
            }
            newItem = std::make_unique<domain::PerishableGood>(
                0, core::SKU(*skuStr), *name, *price, *stock, *threshold,
                category, *vendorId, core::DateTime::fromDateString(*expDateStr));
        } else if (*typeChoice == 3) {
            auto serial = promptNonEmpty(in, out, "Serial Number: ");
            if (!serial.has_value()) {
                return;
            }
            auto months = promptInt(in, out, "Warranty Months [12]: ", 0, 1200, 12);
            if (!months.has_value()) {
                return;
            }
            auto fee = promptDouble(in, out, "Warranty Fee [0.00]: ", 0.0, 0.0);
            if (!fee.has_value()) {
                return;
            }
            newItem = std::make_unique<domain::WarrantyItem>(
                0, core::SKU(*skuStr), *name, *price, *stock, *threshold,
                category, *vendorId, *serial, *months, *fee);
        } else {
            newItem = std::make_unique<domain::StandardCommodity>(
                0, core::SKU(*skuStr), *name, *price, *stock, *threshold,
                category, *vendorId);
        }

        core::ItemId newId = inventoryService_->registerItem(*newItem);
        out << TablePrinter::green(">> Added item '" + *name + "' (SKU: " + *skuStr +
                                   ", ID: " + std::to_string(newId) + ").\n");
    } catch (const std::exception& e) {
        out << TablePrinter::red(">> Failed to add item: " + std::string(e.what()) + "\n");
    }
}

void CliApp::handleVendors(std::ostream& out) const {
    auto vendors = vendorRepo_->findAll();
    out << "\n" << TablePrinter::bold(">> Registered Vendor Directory (") << vendors.size() << " vendors):\n";

    TablePrinter table;
    table.addColumn("ID", 4, Alignment::Right);
    table.addColumn("Vendor Name", 24, Alignment::Left);
    table.addColumn("Contact Email", 26, Alignment::Left);
    table.addColumn("Phone", 14, Alignment::Left);
    table.addColumn("Payment Terms", 14, Alignment::Left);
    table.addColumn("Status", 10, Alignment::Center);

    for (const auto& v : vendors) {
        table.addRow({
            std::to_string(v.getId()),
            v.getName(),
            v.getContactEmail(),
            v.getPhoneNumber(),
            v.getPaymentTerms(),
            v.isActive() ? TablePrinter::green("ACTIVE") : TablePrinter::dim("INACTIVE")
        });
    }

    table.print(out);
}

void CliApp::handleAddVendor(std::istream& in, std::ostream& out) {
    out << "\n" << TablePrinter::bold(">> Add New Vendor\n");

    auto name = promptNonEmpty(in, out, "Vendor Name: ");
    if (!name.has_value()) {
        return;
    }

    auto email = promptNonEmpty(in, out, "Contact Email: ");
    if (!email.has_value()) {
        return;
    }

    out << "Phone Number (optional): ";
    std::string phone;
    if (!readLine(in, phone)) {
        return;
    }

    out << "Address (optional): ";
    std::string address;
    if (!readLine(in, address)) {
        return;
    }

    out << "Payment Terms [Net 30]: ";
    std::string terms;
    if (!readLine(in, terms)) {
        return;
    }
    if (terms.empty()) {
        terms = "Net 30";
    }

    try {
        domain::Vendor vendor(0, *name, *email, phone, address, true, terms);
        core::VendorId id = vendorRepo_->save(vendor);
        out << TablePrinter::green(">> Added vendor '" + *name + "' (ID: " + std::to_string(id) + ").\n");
    } catch (const std::exception& e) {
        out << TablePrinter::red(">> Failed to add vendor: " + std::string(e.what()) + "\n");
    }
}

void CliApp::handleAnalytics(std::ostream& out) const {
    out << "\n" << TablePrinter::bold(">> Business Intelligence & Analytical Reports\n");

    // 1. Reorder alerts
    auto alerts = analyticsService_->generateReorderAlerts();
    out << "\n" << TablePrinter::yellow("--- Low-Stock Reorder Alerts (") << alerts.size() << " items below threshold) ---\n";
    if (alerts.empty()) {
        out << TablePrinter::green("All items have healthy stock levels above reorder thresholds.\n");
    } else {
        TablePrinter table;
        table.addColumn("SKU", 12, Alignment::Left);
        table.addColumn("Product Name", 22, Alignment::Left);
        table.addColumn("Current Stock", 14, Alignment::Right);
        table.addColumn("Threshold", 10, Alignment::Right);
        table.addColumn("Suggested Order", 16, Alignment::Right);
        table.addColumn("Vendor", 22, Alignment::Left);

        for (const auto& a : alerts) {
            table.addRow({
                a.sku,
                a.itemName,
                TablePrinter::red(std::to_string(a.currentStock)),
                std::to_string(a.reorderThreshold),
                TablePrinter::cyan(std::to_string(a.suggestedReorderQuantity)),
                a.vendorName
            });
        }
        table.print(out);
    }

    // 2. Revenue Summary
    auto rev = analyticsService_->generateDailyReport();
    out << "\n" << TablePrinter::bold("--- Today's Financial Summary ---") << "\n";
    out << "  Total Receipts Issued: " << rev.receiptCount << "\n"
        << "  Gross Subtotal       : " << core::Money::format(rev.grossSubtotal) << "\n"
        << "  Total Discounts      : " << core::Money::format(rev.totalDiscount) << "\n"
        << "  Total Tax Collected  : " << core::Money::format(rev.totalTax) << "\n"
        << "  Net Revenue Realized : " << TablePrinter::green(core::Money::format(rev.netGrandTotal)) << "\n"
        << "  Average Ticket Value : " << core::Money::format(rev.averageBasketValue) << "\n";

    // 3. Category Breakdown
    auto catPerf = analyticsService_->generateCategoryBreakdown();
    out << "\n" << TablePrinter::bold("--- Category Sales Performance ---") << "\n";
    if (catPerf.empty()) {
        out << "No sales recorded yet across categories.\n";
    } else {
        TablePrinter table;
        table.addColumn("Category", 18, Alignment::Left);
        table.addColumn("Units Sold", 12, Alignment::Right);
        table.addColumn("Gross Sales", 14, Alignment::Right);
        table.addColumn("Discounts", 12, Alignment::Right);
        table.addColumn("Net Sales", 14, Alignment::Right);

        for (const auto& cp : catPerf) {
            table.addRow({
                cp.categoryName,
                std::to_string(cp.totalUnitsSold),
                core::Money::format(cp.grossRevenue),
                core::Money::format(cp.discountGranted),
                TablePrinter::green(core::Money::format(cp.netRevenue))
            });
        }
        table.print(out);
    }
}

void CliApp::handleAuditLogs(std::ostream& out) const {
    auto logs = inventoryService_->getRecentAuditLogs(20);
    out << "\n" << TablePrinter::bold(">> Recent Inventory Audit Trail (Last 20 operations):\n");

    TablePrinter table;
    table.addColumn("ID", 4, Alignment::Right);
    table.addColumn("SKU", 12, Alignment::Left);
    table.addColumn("Action", 12, Alignment::Center);
    table.addColumn("Delta", 8, Alignment::Right);
    table.addColumn("Prev Qty", 10, Alignment::Right);
    table.addColumn("New Qty", 10, Alignment::Right);
    table.addColumn("Operator", 12, Alignment::Left);
    table.addColumn("Reason", 26, Alignment::Left);

    for (const auto& log : logs) {
        std::string deltaStr = (log.getQuantityDelta() > 0 ? "+" : "") + std::to_string(log.getQuantityDelta());
        std::string actionStr;
        if (log.getAction() == core::AuditAction::SALE) {
            actionStr = TablePrinter::cyan("SALE");
        } else if (log.getAction() == core::AuditAction::RESTOCK) {
            actionStr = TablePrinter::green("RESTOCK");
        } else if (log.getAction() == core::AuditAction::WRITE_OFF) {
            actionStr = TablePrinter::red("WRITE_OFF");
        } else {
            actionStr = TablePrinter::yellow("ADJUST");
        }

        table.addRow({
            std::to_string(log.getId()),
            log.getItemSku(),
            actionStr,
            deltaStr,
            std::to_string(log.getPreviousQuantity()),
            std::to_string(log.getNewQuantity()),
            log.getOperatorId(),
            log.getReason()
        });
    }

    table.print(out);
}

void CliApp::run(std::istream& in, std::ostream& out) {
    displayBanner(out);
    displayMainMenu(out);

    while (true) {
        out << TablePrinter::cyan("\nSelect [0-9, h]: ");
        std::string input;
        if (!readLine(in, input)) {
            out << "\n";
            break;
        }
        if (input.empty()) {
            continue;
        }
        if (input == "h" || input == "H") {
            displayMainMenu(out);
            continue;
        }

        auto choice = parseInt(input);
        if (!choice.has_value()) {
            out << TablePrinter::red("Invalid selection. Enter 0-9 or h for help.\n");
            continue;
        }

        switch (*choice) {
            case 1:
                handleListInventory(out);
                break;
            case 2:
                handlePosBilling(in, out);
                break;
            case 3:
                handleRestock(in, out);
                break;
            case 4:
                handleWriteOff(in, out);
                break;
            case 5:
                handleAddItem(in, out);
                break;
            case 6:
                handleVendors(out);
                break;
            case 7:
                handleAddVendor(in, out);
                break;
            case 8:
                handleAnalytics(out);
                break;
            case 9:
                handleAuditLogs(out);
                break;
            case 0:
                out << TablePrinter::cyan("\nExiting StoreForge POS. Goodbye!\n");
                return;
            default:
                out << TablePrinter::red("Invalid selection. Enter 0-9 or h for help.\n");
                break;
        }
    }
}

} // namespace storeforge::cli
