# 公共发现服务

Compose 编排直接从 GitHub `main` 分支的 `server/` 目录获取 Dockerfile 和服务源码，不需要先克隆仓库。将本文件导入支持 Compose Git 构建上下文的部署界面即可构建并启动；也可在本地运行：

```powershell
docker compose -f server/compose.yaml up --build -d
```

服务使用 Node.js 提供纯 HTTP 接口，监听容器内 `8080` 端口。账号、好友和 IP 数据只保存在内存中，服务重启或心跳超时后会清空。

Compose 将服务仅绑定到宿主机 `127.0.0.1:8080`。请在宿主机的 Nginx、Caddy 或其他反向代理上配置域名和 TLS 证书，并将 HTTPS 请求转发到 `http://127.0.0.1:8080`。客户端的公共服务器地址仍填写 HTTPS，例如 `https://local-team.net`。

Nginx 示例：

```nginx
server {
    listen 443 ssl;
    server_name local-team.net;

    ssl_certificate /etc/letsencrypt/live/local-team.net/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/local-team.net/privkey.pem;

    location / {
        proxy_pass http://127.0.0.1:8080;
        proxy_set_header Host $host;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    }
}
```

Compose 默认启用 `TRUST_PROXY=1`，服务使用反向代理传入的 `X-Forwarded-For` 获取客户端公网 IP。由于该头仅在服务端口绑定到回环地址、并由本机反向代理访问时信任，请勿将容器端口改为公网可访问的绑定。

`POST /api/set/{accountId}` 更新好友 ID 或本机 IP。`POST /api/pulse` 续期 20 秒在线租约，并返回在线且存在单向或双向好友关系的账号 IP。客户端每 5 秒请求一次。

请求使用账号 RSA-4096 公钥和 RSA-PSS/SHA-256 签名。服务端校验公钥指纹与账号 ID。服务只负责地址发现，不转发应用数据。
