#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace printora {

enum class OrderType { Document, Presentation, Poster };
enum class OrderStatus { Pending, Printing, Ready, Completed };
enum class PrintService { ColorPrinting, Binding, Lamination };

struct Order {
    std::string id, student_name, title;
    OrderType type;
    int pages, copies;
    bool urgent;
    std::vector<PrintService> services;
    std::int64_t total_piastres;
    OrderStatus status;
    std::string created_at;
};

}
