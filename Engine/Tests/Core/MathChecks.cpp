#include <cmath>
#include <initializer_list>
#include <limits>

#include <TestRunner.h>

#include <Runtime/Core/Math.h>

namespace SnowyArk
{

void TestRunner::RunMathChecks()
{
    const auto checkScalar = []<typename Scalar>(const Scalar zero)
    {
        using Limits = std::numeric_limits<Scalar>;
        for (const Scalar value : { zero, -zero, Scalar(1), Scalar(-1), Limits::max(), Limits::lowest(), Limits::min(), Limits::denorm_min() })
        {
            Require(Math::IsFinite(value), "Math accepts finite scalar values without narrowing their range");
        }
        for (const Scalar value : { Limits::quiet_NaN(), Limits::infinity(), -Limits::infinity() })
        {
            Require(!Math::IsFinite(value), "Math rejects NaN and positive or negative infinity for scalars");
        }
    };
    checkScalar(0.0f);
    checkScalar(0.0);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    const float largest = std::numeric_limits<float>::max();
    const auto checkComponents = [&](const auto finite)
    {
        Require(Math::IsFinite(finite), "Math accepts values whose components are all finite");
        for (const float invalid : { nan, infinity, -infinity })
        {
            for (int axis = 0; axis < finite.length(); ++axis)
            {
                auto value = finite;
                value[axis] = invalid;
                Require(!Math::IsFinite(value), "Math rejects each nonfinite vector or quaternion component");
            }
        }
    };
    checkComponents(glm::vec2(largest, -largest));
    checkComponents(glm::vec3(-1.0f, 0.0f, 450.0f));
    checkComponents(glm::vec4(1.0f, 2.0f, 3.0f, -0.0f));
    checkComponents(glm::quat(0.0f, 0.0f, 0.0f, 0.0f));
    Require(Math::IsFinite(glm::mat4(0.0f)), "A finite matrix need not be invertible");
    for (const float invalid : { nan, infinity, -infinity })
    {
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                glm::mat4 matrix(1.0f);
                matrix[column][row] = invalid;
                Require(!Math::IsFinite(matrix), "Math checks every matrix component for finiteness");
            }
        }
    }

    const glm::vec3 angles { 30.0f, 40.0f, 50.0f };
    const auto expected = glm::angleAxis(glm::radians(angles.y), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(glm::radians(angles.x), glm::vec3(1.0f, 0.0f, 0.0f)) *
                          glm::angleAxis(glm::radians(angles.z), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto rotation = Math::EulerToQuaternion(angles);
    Require(glm::length(rotation - expected) < 1.0e-6f, "Math composes degree inputs in ZXY order without a Transform");
    for (const float magnitude : { 1.0e-30f, 1.0f, 1.0e30f })
    {
        const auto scaled = rotation * magnitude;
        Require(glm::length(Math::NormalizeQuaternion(scaled) - rotation) < 1.0e-6f, "Math normalizes small and large finite quaternions");
        Require(glm::length(Math::QuaternionToEuler(scaled) - angles) < 0.001f, "Math converts nonunit quaternions into canonical angles");
        Require(Math::ClosestEulerAngles(scaled, angles) == angles, "Math accepts nonunit rotations when choosing a hint");
    }
    const auto next = Math::EulerToQuaternion({ 0.0f, 0.0f, 1.0f });
    const auto wrapped = Math::ClosestEulerAngles(next, { 0.0f, 0.0f, 359.0f });
    const auto negative = Math::ClosestEulerAngles(next, { 0.0f, 0.0f, -359.0f });
    Require(std::abs(wrapped.z - 361.0f) < 0.001f && std::abs(negative.z + 359.0f) < 0.001f, "Math uses only the supplied hint and retains no editing history");

    for (const auto invalid : { glm::quat(0.0f, 0.0f, 0.0f, 0.0f), glm::quat(nan, 0.0f, 0.0f, 0.0f), glm::quat(infinity, 0.0f, 0.0f, 0.0f) })
    {
        RequireThrows([&] { (void)Math::NormalizeQuaternion(invalid); }, "Math rejects invalid normalization input");
        RequireThrows([&] { (void)Math::QuaternionToEuler(invalid); }, "Math rejects invalid Euler conversion input");
        RequireThrows([&] { (void)Math::ClosestEulerAngles(invalid, angles); }, "Math rejects invalid hint rotation input");
    }
    for (const float invalid : { nan, infinity })
    {
        RequireThrows([&] { (void)Math::EulerToQuaternion({ invalid, 0.0f, 0.0f }); }, "Math rejects nonfinite Euler angles");
        RequireThrows([&] { (void)Math::ClosestEulerAngles(rotation, { 0.0f, invalid, 0.0f }); }, "Math rejects nonfinite Euler hints");
    }
}

}
