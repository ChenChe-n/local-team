FROM node:22-alpine
RUN apk add --no-cache su-exec
WORKDIR /app
ENV NODE_ENV=production PORT=8443 HOST=0.0.0.0
COPY index.js package.json ./
COPY docker-entrypoint.sh ./docker-entrypoint.sh
RUN chmod 755 ./docker-entrypoint.sh
EXPOSE 8443
ENTRYPOINT ["./docker-entrypoint.sh"]
