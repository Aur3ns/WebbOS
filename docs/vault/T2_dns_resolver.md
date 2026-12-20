# T2 — CWebbRawNet DNS Resolver (Advanced)

**Date:** 2026-12-19
**Status:** IMPLEMENTED

## API

```cpp
TInt DnsResolve(const TDesC8& aHostname, TUint32& aAddr, TInt aTimeoutUs = 3000000);
void SetDnsServer(TUint32 aAddr);
TUint32 DnsServer() const;
```

## Protocol Implementation

RFC 1035 compliant DNS query over UDP port 53.

### Query Building (`BuildDnsQuery`)
- 12-byte DNS header: standard query, RD=1, QDCOUNT=1
- QNAME: hostname split on dots, each label prefixed with length byte, null terminated
- QTYPE=1 (A record), QCLASS=1 (IN)
- Transaction ID: sequential from iDnsId

### Response Parsing (`ParseDnsResponse`)
- Validates: QR bit, RCODE=0 (NOERROR), ANCOUNT>0, matching transaction ID
- Skips question section (handles both inline names and compressed pointers)
- Iterates answer RRs looking for TYPE=A, RDLENGTH=4
- Returns first A record as TUint32 (host byte order, little-endian ARM)
- Handles DNS name compression (0xC0 pointer prefix)

### Wire Format
```
Query:  ETH(14) + IP(20) + UDP(8) + DNS(12+QNAME+4)
        → sent to iDnsServer:53 from local:10053
Reply:  parsed from UdpRecv on port 10053
```

## QEMU Behavior

QEMU user-mode networking provides DNS at 10.0.2.3:
- Forwards UDP DNS queries to host resolver
- Responds with valid DNS replies
- Does NOT respond to ICMP (ping 10.0.2.3 times out)

## Files

- `webb_rawnet.h`: DnsResolve, SetDnsServer, iDnsServer, iDnsId, BuildDnsQuery, ParseDnsResponse
- `webb_rawnet.cpp`: ~120 lines implementation appended after TcpAccept
