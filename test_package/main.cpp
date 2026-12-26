#include <include/datalayer.h>

#ifdef USE_FMT
#include <fmt/format.h>
#endif

#ifdef USE_OPCUA_ADAPTER
#include <opcUaAdapter.h>
#endif

#ifdef USE_COAP_ADAPTER
#include <coapAdapter.h>
#endif

#ifdef USE_REST_JSON_ADAPTER
#include <restJsonAdapter.h>
#endif

int main()
{
#ifdef USE_FMT
    return fmt::format("{}", consumerValue()) == "42" ? 0 : 1;
#else
    return consumerValue() == 42 ? 0 : 1;
#endif
}
