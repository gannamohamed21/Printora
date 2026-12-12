#include "PrintCreator.hpp"
#include "PatternMonitor.hpp"

namespace printora {

std::unique_ptr<PrintProduct> DocumentCreator::createProduct(int pages, int copies) {
    auto product = std::make_unique<DocumentProduct>(pages, copies);
    monitor::pricing(monitor::Pattern::FactoryMethod, "DocumentCreator", "Created DocumentProduct.");
    return product;
}

std::unique_ptr<PrintProduct> PresentationCreator::createProduct(int pages, int copies) {
    auto product = std::make_unique<PresentationProduct>(pages, copies);
    monitor::pricing(monitor::Pattern::FactoryMethod, "PresentationCreator", "Created PresentationProduct.");
    return product;
}

std::unique_ptr<PrintProduct> PosterCreator::createProduct(int pages, int copies) {
    auto product = std::make_unique<PosterProduct>(pages, copies);
    monitor::pricing(monitor::Pattern::FactoryMethod, "PosterCreator", "Created PosterProduct.");
    return product;
}

}
