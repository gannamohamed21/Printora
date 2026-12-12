#pragma once

#include "PrintProduct.hpp"

#include <memory>

namespace printora {

class PrintDecorator : public PrintProduct {
protected:
    explicit PrintDecorator(std::unique_ptr<PrintProduct> product);

    std::unique_ptr<PrintProduct> product;
};

class ColorPrintingDecorator : public PrintDecorator {
public:
    ColorPrintingDecorator(std::unique_ptr<PrintProduct> product, int pages, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    std::int64_t pageCount;
};

class BindingDecorator : public PrintDecorator {
public:
    BindingDecorator(std::unique_ptr<PrintProduct> product, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    int copyCount;
};

class LaminationDecorator : public PrintDecorator {
public:
    LaminationDecorator(std::unique_ptr<PrintProduct> product, int pages, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    std::int64_t pageCount;
};

}
