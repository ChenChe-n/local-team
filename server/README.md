# 公共发现服务

服务端镜像由 GitHub Actions 自动构建并发布到 `ghcr.io/chenche-n/local-team-server:edge`，支持 `linux/amd64` 和 `linux/arm64`。部署端只需从 GHCR 拉取镜像，不需要 Git、Buildx 或本地构建插件。首次发布后，请在 GitHub 仓库的 **Packages → local-team-server → Package settings** 中将镜像可见性设为 **Public**，这样部署端无需 GHCR 登录即可拉取。之后在 Docker 编排管理界面导入下面的 Compose 文件地址即可部署：

`https://raw.githubusercontent.com/ChenChe-n/local-team/main/server/compose.yaml`

`pull_policy: always` 会在部署时检查并拉取最新 `edge` 镜像。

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
