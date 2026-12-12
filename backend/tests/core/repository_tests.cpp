#include "DatabaseTestSupport.hpp"
#include "OrderRepository.hpp"

#include <iostream>

namespace printora {
namespace {

void testRepository() {
    TemporaryDatabase temporary;
    const Order sample{
        "", "O'Brien", "SELECT * FROM orders;", OrderType::Presentation, 10, 2, true,
        {PrintService::Binding, PrintService::ColorPrinting, PrintService::Lamination},
        5000000123, OrderStatus::Pending, "2026-12-09T10:30:00Z"
    };
    std::string firstId;

    {
        OrderRepository repository(temporary.path());
        check(repository.listOrders().empty(), "A new database should have no orders.");
        firstId = repository.saveOrder(sample);
        check(firstId == "ORD-1001", "The first order should start at ORD-1001.");

        const auto saved = repository.getOrderById(firstId);
        check(saved.has_value(), "The saved order was not found.");
        check(saved->id == firstId && saved->student_name == sample.student_name &&
              saved->title == sample.title && saved->type == sample.type &&
              saved->pages == sample.pages && saved->copies == sample.copies &&
              saved->urgent == sample.urgent && saved->status == sample.status &&
              saved->created_at == sample.created_at, "Order fields did not round-trip.");
        check(saved->services == sample.services, "Services lost their original order.");
        check(saved->total_piastres == sample.total_piastres, "The 64-bit price did not round-trip.");
        check(!repository.getOrderById("ORD-9999"), "An unknown order should not exist.");
        check(repository.updateStatus(firstId, OrderStatus::Pending, OrderStatus::Printing),
              "The repository did not save the status change.");
    }

    {
        OrderRepository repository(temporary.path());
        const auto previous = repository.getOrderById(firstId);
        check(previous && previous->status == OrderStatus::Printing &&
              previous->services == sample.services &&
              previous->total_piastres == sample.total_piastres,
              "Data was lost when reopening the database.");
        const auto secondId = repository.saveOrder(sample);
        check(secondId == "ORD-1002", "The order sequence did not survive reopening.");
        const auto all = repository.listOrders();
        check(all.size() == 2, "Listing did not return both orders.");
        bool foundFirst = false;
        bool foundSecond = false;
        for (const auto& order : all) {
            foundFirst = foundFirst || order.id == firstId;
            foundSecond = foundSecond || order.id == secondId;
            check(order.services == sample.services, "Listing did not load ordered services.");
        }
        check(foundFirst && foundSecond, "Listing returned the wrong orders.");
    }
}

}
}

int main() {
    try {
        printora::testRepository();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
