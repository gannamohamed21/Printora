#pragma once

#include "Order.hpp"

namespace printora {

struct PriceQuote {
    std::int64_t total_piastres;
    std::string description;
    std::int64_t base_piastres;
    std::vector<std::int64_t> service_piastres;
};

class PricingService {
public:
    PriceQuote quote(
        OrderType type,
        int pages,
        int copies,
        const std::vector<PrintService>& services
    ) const;
};

}
