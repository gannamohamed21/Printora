#pragma once

#include "PrintProduct.hpp"

#include <memory>

namespace printora {

class PrintCreator {
public:
    virtual std::unique_ptr<PrintProduct> createProduct(int pages, int copies) = 0;
    virtual ~PrintCreator() = default;
};

class DocumentCreator : public PrintCreator {
public:
    std::unique_ptr<PrintProduct> createProduct(int pages, int copies) override;
};

class PresentationCreator : public PrintCreator {
public:
    std::unique_ptr<PrintProduct> createProduct(int pages, int copies) override;
};

class PosterCreator : public PrintCreator {
public:
    std::unique_ptr<PrintProduct> createProduct(int pages, int copies) override;
};

}
