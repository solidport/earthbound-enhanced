/* common/upnp.c: the text of UPnP (SSDP, the router's description, SOAP).
 * Addresses from the documentation range. */
#include "upnp.h"
#include "udp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const char ssdp[] =
    "HTTP/1.1 200 OK\r\n"
    "CACHE-CONTROL: max-age=120\r\n"
    "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
    "USN: uuid:00000000-0000-0000-0000-000000000000::urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
    "EXT:\r\n"
    "SERVER: Router UPnP/1.1 MiniUPnPd/2.3\r\n"
    "Location: http://192.0.2.1:5000/rootDesc.xml\r\n"
    "\r\n";

/* the shape of a common router's description (miniupnpd) */
static const char desc[] =
    "<?xml version=\"1.0\"?>\r\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\"><specVersion><major>1</major></specVersion>"
    "<device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>"
    "<serviceList><service><serviceType>urn:schemas-microsoft-com:service:OSInfo:1</serviceType>"
    "<controlURL>/ctl/OSInfo</controlURL></service></serviceList>"
    "<deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType>"
    "<serviceList><service><serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType>"
    "<controlURL>/ctl/CmnIfCfg</controlURL></service></serviceList>"
    "<deviceList><device><deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType>"
    "<serviceList><service>\n  <serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>\n"
    "  <serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId>\n  <controlURL>/ctl/IPConn</controlURL>\n"
    "  <eventSubURL>/evt/IPConn</eventSubURL><SCPDURL>/WANIPCn.xml</SCPDURL></service></serviceList>"
    "</device></deviceList></device></deviceList></device></root>";

int main(void)
{
    char t[2048], url[192], path[160], svc[96];
    uint32_t ip;
    uint16_t port;

    CHECK(eb_upnp_msearch(0, t, sizeof t) > 0 && strstr(t, "M-SEARCH * HTTP/1.1\r\n") && strstr(t, "InternetGatewayDevice:1") &&
          strstr(t, "MAN: \"ssdp:discover\"") && !strcmp(t + strlen(t) - 4, "\r\n\r\n"));
    CHECK(eb_upnp_msearch(2, t, sizeof t) > 0 && strstr(t, "WANIPConnection:1"));
    CHECK(eb_upnp_msearch(3, t, sizeof t) < 0);

    /* an answer: where the description is (header names in any case) */
    CHECK(eb_upnp_location(ssdp, (int)strlen(ssdp), url, sizeof url) && !strcmp(url, "http://192.0.2.1:5000/rootDesc.xml"));
    CHECK(!eb_upnp_location("HTTP/1.1 200 OK\r\nST: x\r\n\r\n", 26, url, sizeof url));
    CHECK(eb_upnp_split_url("http://192.0.2.1:5000/rootDesc.xml", &ip, &port, path, sizeof path) &&
          ip == 0xC0000201u && port == 5000 && !strcmp(path, "/rootDesc.xml"));
    CHECK(eb_upnp_split_url("http://192.0.2.1/", &ip, &port, path, sizeof path) && port == 80 && !strcmp(path, "/"));
    CHECK(!eb_upnp_split_url("https://192.0.2.1/x", &ip, &port, path, sizeof path));
    CHECK(!eb_upnp_split_url("http://router.home/x", &ip, &port, path, sizeof path));   /* (names: no) */

    /* the description: the WANIPConnection's control address, not the others */
    CHECK(eb_upnp_control(desc, (int)strlen(desc), "http://192.0.2.1:5000/rootDesc.xml", url, sizeof url, svc, sizeof svc));
    CHECK(!strcmp(url, "http://192.0.2.1:5000/ctl/IPConn") && !strcmp(svc, "urn:schemas-upnp-org:service:WANIPConnection:1"));
    {   /* a URLBase, a control URL without the slash, and only a PPP connection */
        const char *d2 = "<root><URLBase>http://192.0.2.1:49000/</URLBase><service><serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1"
                         "</serviceType><controlURL>upnp/control/WANPPPConn1</controlURL></service></root>";
        CHECK(eb_upnp_control(d2, (int)strlen(d2), "http://192.0.2.1:49000/igddesc.xml", url, sizeof url, svc, sizeof svc));
        CHECK(!strcmp(url, "http://192.0.2.1:49000/upnp/control/WANPPPConn1") && strstr(svc, "WANPPPConnection:1"));
        const char *d3 = "<root><service><serviceType>urn:x:service:Other:1</serviceType><controlURL>/a</controlURL></service></root>";
        CHECK(!eb_upnp_control(d3, (int)strlen(d3), "http://192.0.2.1/", url, sizeof url, svc, sizeof svc));
    }

    /* the requests */
    CHECK(eb_upnp_get(t, sizeof t, 0xC0000201u, 5000, "/rootDesc.xml") > 0 && !strncmp(t, "GET /rootDesc.xml HTTP/1.1\r\nHost: 192.0.2.1:5000\r\n", 50));
    char args[640];
    CHECK(eb_upnp_add_args(args, sizeof args, 52525, 0xC0000205u, 3600, "EarthBound Enhanced") > 0);
    CHECK(strstr(args, "<NewExternalPort>52525</NewExternalPort>") && strstr(args, "<NewProtocol>UDP</NewProtocol>") &&
          strstr(args, "<NewInternalClient>192.0.2.5</NewInternalClient>") && strstr(args, "<NewLeaseDuration>3600</NewLeaseDuration>"));
    int n = eb_upnp_soap(t, sizeof t, 0xC0000201u, 5000, "/ctl/IPConn", "urn:schemas-upnp-org:service:WANIPConnection:1", "AddPortMapping", args);
    CHECK(n > 0 && !strncmp(t, "POST /ctl/IPConn HTTP/1.1\r\n", 27));
    CHECK(strstr(t, "SOAPAction: \"urn:schemas-upnp-org:service:WANIPConnection:1#AddPortMapping\"\r\n") != NULL);
    CHECK(strstr(t, "<u:AddPortMapping xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\"><NewRemoteHost>") != NULL);
    {   /* Content-Length is the body's length */
        const char *cl = strstr(t, "Content-Length: "), *body = strstr(t, "\r\n\r\n");
        CHECK(cl && body && atoi(cl + 16) == (int)strlen(body + 4));
    }
    CHECK(eb_upnp_delete_args(args, sizeof args, 52525) > 0 && strstr(args, "<NewExternalPort>52525</NewExternalPort>") && !strstr(args, "Internal"));

    /* the answers */
    const char *ok = "HTTP/1.1 200 OK\r\nContent-Type: text/xml\r\n\r\n<s:Envelope><s:Body><u:GetExternalIPAddressResponse>"
                     "<NewExternalIPAddress>198.51.100.7</NewExternalIPAddress></u:GetExternalIPAddressResponse></s:Body></s:Envelope>";
    CHECK(eb_upnp_status(ok, (int)strlen(ok)) == 200 && eb_upnp_fault(ok, (int)strlen(ok)) == 0);
    char v[32];
    CHECK(eb_upnp_value(ok, (int)strlen(ok), "NewExternalIPAddress", v, sizeof v) && !strcmp(v, "198.51.100.7"));
    const char *bad = "HTTP/1.1 500 Internal Server Error\r\n\r\n<s:Envelope><s:Body><s:Fault><detail><UPnPError>"
                      "<errorCode>718</errorCode><errorDescription>ConflictInMappingEntry</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>";
    CHECK(eb_upnp_status(bad, (int)strlen(bad)) == 500 && eb_upnp_fault(bad, (int)strlen(bad)) == 718);
    CHECK(eb_upnp_status("HTTP/1.", 7) == 0 && eb_upnp_status("garbage here!", 13) == 0);

    printf(fails ? "test_upnp: %d failed\n" : "test_upnp: all passed\n", fails);
    return fails != 0;
}
