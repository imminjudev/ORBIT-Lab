
#include <iostream>
#include <iomanip>

#include "core/Vector3.hpp"

using orbit::Vector3;

void printVector(const Vector3& vector)
{
    std::cout << "("
              << vector.getX() << ", "
              << vector.getY() << ", "
              << vector.getZ() << ")\n";
}

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    std::cout << std::fixed << std::setprecision(3);

    Vector3 a(3.0, 4.0, 0.0);
    Vector3 b(1.0, 2.0, 3.0);

    std::cout << "[TEST] Vector3\n\n";

    std::cout << "Vector A: ";
    printVector(a);

    std::cout << "Vector B: ";
    printVector(b);

    std::cout << "A + B: ";
    printVector(a + b);

    std::cout << "A - B: ";
    printVector(a - b);

    std::cout << "A * 2: ";
    printVector(a * 2.0);

    std::cout << "A / 2: ";
    printVector(a / 2.0);

    std::cout << "Magnitude of A: "
              << a.magnitude() << "\n";

    std::cout << "Dot product: "
              << a.dot(b) << "\n";

    std::cout << "Cross product: ";
    printVector(a.cross(b));

    std::cout << "Normalized A: ";
    printVector(a.normalized());

    std::cout << "Distance: "
              << a.distanceTo(b) << "\n";

    return 0;
}
