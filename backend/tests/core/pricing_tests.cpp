#include "PricingService.hpp"

#include <iostream>
#include <stdexcept>

namespace {

using namespace printora;

bool checkQuote(const PriceQuote& quote, std::int64_t total, const std::string& description) {
    if (quote.total_piastres == total && quote.description == description) {
        return true;
    }

    std::cerr << "Expected " << description << " at " << total << " piastres, got "
              << quote.description << " at " << quote.total_piastres << " piastres.\n";
    return false;
}

bool checkInvalidQuote(
    const PricingService& pricing,
    OrderType type,
    int pages,
    int copies,
    const std::vector<PrintService>& services,
    const std::string& message
) {
    try {
        pricing.quote(type, pages, copies, services);
    } catch (const std::invalid_argument& error) {
        if (error.what() == message) {
            return true;
        }
        std::cerr << "Expected error '" << message << "', got '" << error.what() << "'.\n";
        return false;
    }

    std::cerr << "Expected error '" << message << "', but the quote succeeded.\n";
    return false;
}

}

int main() {
    const PricingService pricing;
    const auto document = OrderType::Document;
    const auto color = PrintService::ColorPrinting;
    const auto binding = PrintService::Binding;
    const auto lamination = PrintService::Lamination;

    const bool validQuotes =
        checkQuote(pricing.quote(document, 1, 1, {}), 50, "Document") &&
        checkQuote(pricing.quote(document, 10, 2, {}), 1000, "Document") &&
        checkQuote(pricing.quote(OrderType::Presentation, 8, 3, {}), 2400, "Presentation") &&
        checkQuote(pricing.quote(OrderType::Poster, 2, 3, {}), 3000, "Poster") &&
        checkQuote(pricing.quote(document, 10, 2, {color}), 3000, "Document + Color Printing") &&
        checkQuote(pricing.quote(document, 10, 2, {binding}), 2500, "Document + Binding") &&
        checkQuote(pricing.quote(document, 10, 2, {lamination}), 5000, "Document + Lamination") &&
        checkQuote(pricing.quote(document, 10, 2, {color, binding}),
                   4500, "Document + Color Printing + Binding") &&
        checkQuote(pricing.quote(document, 10, 2, {color, binding, lamination}),
                   8500, "Document + Color Printing + Binding + Lamination") &&
        checkQuote(pricing.quote(OrderType::Poster, 1000, 100, {lamination, binding, color}),
                   80075000, "Poster + Lamination + Binding + Color Printing");

    const bool invalidQuotes =
        checkInvalidQuote(pricing, document, 0, 1, {}, "Pages must be between 1 and 1000.") &&
        checkInvalidQuote(pricing, document, 1001, 1, {}, "Pages must be between 1 and 1000.") &&
        checkInvalidQuote(pricing, document, 1, -1, {}, "Copies must be between 1 and 100.") &&
        checkInvalidQuote(pricing, document, 1, 101, {}, "Copies must be between 1 and 100.") &&
        checkInvalidQuote(pricing, document, 10, 2, {color, binding, color},
                          "Duplicate printing service.") &&
        checkInvalidQuote(pricing, static_cast<OrderType>(99), 1, 1, {}, "Invalid order type.") &&
        checkInvalidQuote(pricing, document, 1, 1, {static_cast<PrintService>(99)},
                          "Invalid printing service.");

    return validQuotes && invalidQuotes ? 0 : 1;
}
