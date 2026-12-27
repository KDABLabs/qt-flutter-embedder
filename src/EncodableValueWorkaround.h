/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

// Force-included with GCC, as it has to come before Flutter's header. Since GCC 15, std::variant's operators can't
// compare an EncodableValue, as they recurse into EncodableList's. Clang fails if they're declared.

#if __cplusplus >= 202002L

namespace flutter {
class EncodableValue;
inline bool operator<(const EncodableValue &lhs, const EncodableValue &rhs);
inline bool operator>(const EncodableValue &lhs, const EncodableValue &rhs);
inline bool operator<=(const EncodableValue &lhs, const EncodableValue &rhs);
inline bool operator>=(const EncodableValue &lhs, const EncodableValue &rhs);
inline bool operator==(const EncodableValue &lhs, const EncodableValue &rhs);
inline bool operator!=(const EncodableValue &lhs, const EncodableValue &rhs);
}

#include <flutter/encodable_value.h>

namespace flutter {
inline bool operator<(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) < static_cast<const EncodableValue::super &>(rhs);
}

inline bool operator>(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) > static_cast<const EncodableValue::super &>(rhs);
}

inline bool operator<=(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) <= static_cast<const EncodableValue::super &>(rhs);
}

inline bool operator>=(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) >= static_cast<const EncodableValue::super &>(rhs);
}

inline bool operator==(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) == static_cast<const EncodableValue::super &>(rhs);
}

inline bool operator!=(const EncodableValue &lhs, const EncodableValue &rhs)
{
    return static_cast<const EncodableValue::super &>(lhs) != static_cast<const EncodableValue::super &>(rhs);
}
}

#endif
