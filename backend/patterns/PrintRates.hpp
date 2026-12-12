#pragma once

#include <cstdint>
#include <stdexcept>

namespace printora {

inline constexpr std::int64_t documentPagePrice = 50;
inline constexpr std::int64_t presentationPagePrice = 100;
inline constexpr std::int64_t posterPagePrice = 500;
inline constexpr std::int64_t colorPagePrice = 100;
inline constexpr std::int64_t bindingCopyPrice = 750;
inline constexpr std::int64_t laminationPagePrice = 200;

inline int checkedCopies(int copies) {
    if (copies < 1 || copies > 100) {
        throw std::invalid_argument("Copies must be between 1 and 100.");
    }
    return copies;
}

inline std::int64_t printedPages(int pages, int copies) {
    if (pages < 1 || pages > 1000) {
        throw std::invalid_argument("Pages must be between 1 and 1000.");
    }
    return static_cast<std::int64_t>(pages) * checkedCopies(copies);
}

}
