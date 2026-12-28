#include <string_view>

%:define STR(x) %:x
%:define M(x) STR(x)
%:define JOIN(a,b) a %:%: b
%:define NAME(x) JOIN(value,x)
%:define ALIAS %: %:%: %:
%:if defined(NAME) and not defined(BANNED)
constexpr int NAME(_1) = 7;
%:else
%:error not defined
%:endif

struct Value <% int x; %>;
template<class T> struct Cell <% T value; %>;

int main() <%
    int team<:2:> = <%value_1, 5%>;
    Cell<::Value> entry{};
    entry.value.x = team<:1:>;
    if (std::string_view(M(JOIN(<,:))) != "<:") return -1;
    if (std::string_view(M(ALIAS)) != "%:%:") return -2;
    return 10 * team<:0:> + entry.value.x;
%>
