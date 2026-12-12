#include "PricingService.hpp"
#include "PrintCreator.hpp"
#include "PrintDecorator.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace printora {
namespace {

std::unique_ptr<PrintCreator> selectCreator(OrderType type) {
    switch (type) {
    case OrderType::Document:
        return std::make_unique<DocumentCreator>();
    case OrderType::Presentation:
        return std::make_unique<PresentationCreator>();
    case OrderType::Poster:
        return std::make_unique<PosterCreator>();
    }
    throw std::invalid_argument("Invalid order type.");
}

}

PriceQuote PricingService::quote(
    OrderType type,
    int pages,
    int copies,
    const std::vector<PrintService>& services
) const {
    auto creator = selectCreator(type);
    auto product = creator->createProduct(pages, copies);
    const auto base = product->cost();
    auto subtotal = base;
    std::vector<std::int64_t> serviceCosts;

    for (auto service = services.begin(); service != services.end(); ++service) {
        if (std::find(services.begin(), service, *service) != service) {
            throw std::invalid_argument("Duplicate printing service.");
        }

        switch (*service) {
        case PrintService::ColorPrinting:
            product = std::make_unique<ColorPrintingDecorator>(std::move(product), pages, copies);
            break;
        case PrintService::Binding:
            product = std::make_unique<BindingDecorator>(std::move(product), copies);
            break;
        case PrintService::Lamination:
            product = std::make_unique<LaminationDecorator>(std::move(product), pages, copies);
            break;
        default:
            throw std::invalid_argument("Invalid printing service.");
        }
        const auto decoratedCost = product->cost();
        serviceCosts.push_back(decoratedCost - subtotal);
        subtotal = decoratedCost;
    }

    return {subtotal, product->description(), base, std::move(serviceCosts)};
}

}
