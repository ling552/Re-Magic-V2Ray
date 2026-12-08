package conf

import (
	"github.com/xtls/xray-core/common/errors"
	"github.com/xtls/xray-core/common/protocol"
	"github.com/xtls/xray-core/proxy/anytls"
	"google.golang.org/protobuf/proto"
)

// AnyTLSClientConfig is the JSON form of an AnyTLS outbound. The TLS block lives
// in streamSettings (AnyTLS always runs over TLS); settings carries the account.
type AnyTLSClientConfig struct {
	Address  *Address `json:"address"`
	Port     uint16   `json:"port"`
	Password string   `json:"password"`
}

func (c *AnyTLSClientConfig) Build() (proto.Message, error) {
	if c.Address == nil {
		return nil, errors.New("anytls: address is not set")
	}
	if c.Port == 0 {
		return nil, errors.New("anytls: port is not set")
	}
	return &anytls.ClientConfig{
		Server: &protocol.ServerEndpoint{
			Address: c.Address.Build(),
			Port:    uint32(c.Port),
		},
		Password: c.Password,
	}, nil
}
