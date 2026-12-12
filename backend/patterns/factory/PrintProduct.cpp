#include "PrintProduct.hpp"
#include "PrintRates.hpp"

namespace printora {

DocumentProduct::DocumentProduct(int pages, int copies)
    : pageCount(printedPages(pages, copies)) {}

std::int64_t DocumentProduct::cost() const {
    return pageCount * documentPagePrice;
}

std::string DocumentProduct::description() const {
    return "Document";
}

PresentationProduct::PresentationProduct(int pages, int copies)
    : pageCount(printedPages(pages, copies)) {}

std::int64_t PresentationProduct::cost() const {
    return pageCount * presentationPagePrice;
}

std::string PresentationProduct::description() const {
    return "Presentation";
}

PosterProduct::PosterProduct(int pages, int copies)
    : pageCount(printedPages(pages, copies)) {}

std::int64_t PosterProduct::cost() const {
    return pageCount * posterPagePrice;
}

std::string PosterProduct::description() const {
    return "Poster";
}

}
