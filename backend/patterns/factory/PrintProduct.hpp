#pragma once

#include <cstdint>
#include <string>

namespace printora {

class PrintProduct {
public:
    virtual std::int64_t cost() const = 0;
    virtual std::string description() const = 0;
    virtual ~PrintProduct() = default;
};

class DocumentProduct : public PrintProduct {
public:
    DocumentProduct(int pages, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    std::int64_t pageCount;
};

class PresentationProduct : public PrintProduct {
public:
    PresentationProduct(int pages, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    std::int64_t pageCount;
};

class PosterProduct : public PrintProduct {
public:
    PosterProduct(int pages, int copies);
    std::int64_t cost() const override;
    std::string description() const override;

private:
    std::int64_t pageCount;
};

}
