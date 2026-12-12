#include "PrintDecorator.hpp"
#include "PatternMonitor.hpp"
#include "PrintRates.hpp"

#include <utility>

namespace printora {

PrintDecorator::PrintDecorator(std::unique_ptr<PrintProduct> product)
    : product(std::move(product)) {
    if (!this->product) {
        throw std::invalid_argument("A print decorator requires a product.");
    }
}

ColorPrintingDecorator::ColorPrintingDecorator(
    std::unique_ptr<PrintProduct> product, int pages, int copies)
    : PrintDecorator(std::move(product)), pageCount(printedPages(pages, copies)) {
    monitor::pricing(monitor::Pattern::Decorator, "ColorPrintingDecorator", "Added Color Printing to the print product.");
}

std::int64_t ColorPrintingDecorator::cost() const {
    return product->cost() + pageCount * colorPagePrice;
}

std::string ColorPrintingDecorator::description() const {
    return product->description() + " + Color Printing";
}

BindingDecorator::BindingDecorator(std::unique_ptr<PrintProduct> product, int copies)
    : PrintDecorator(std::move(product)), copyCount(checkedCopies(copies)) {
    monitor::pricing(monitor::Pattern::Decorator, "BindingDecorator", "Added Binding to the print product.");
}

std::int64_t BindingDecorator::cost() const {
    return product->cost() + copyCount * bindingCopyPrice;
}

std::string BindingDecorator::description() const {
    return product->description() + " + Binding";
}

LaminationDecorator::LaminationDecorator(
    std::unique_ptr<PrintProduct> product, int pages, int copies)
    : PrintDecorator(std::move(product)), pageCount(printedPages(pages, copies)) {
    monitor::pricing(monitor::Pattern::Decorator, "LaminationDecorator", "Added Lamination to the print product.");
}

std::int64_t LaminationDecorator::cost() const {
    return product->cost() + pageCount * laminationPagePrice;
}

std::string LaminationDecorator::description() const {
    return product->description() + " + Lamination";
}

}
