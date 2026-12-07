#ifndef ABO_MSGC_CONFIG_H
#define ABO_MSGC_CONFIG_H

#define ABO_MSGC_CHANNEL          0u
#define ABO_MSGC_LINK             1u
#define ABO_MSGC_CONFIGURATION_ID 0x6B78D8F4u

#define ABO_MSGC_STREAM_LIST(X) \
   X(1u, 568u, 564u) \
   X(2u, 256u, 256u)

#define ABO_MSGC_DEVICE_SERVICE_LIST(X) X(1u, 1u)

#define ABO_MSGC_HOST_SERVICE_LIST(X) X(1u, 2u)

#define ABO_MSGC_HOST_GROUP_LIST(X) X(0x0Au)

#endif /* ABO_MSGC_CONFIG_H */
