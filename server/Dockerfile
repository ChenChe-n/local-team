FROM node:22-alpine
WORKDIR /app
ENV NODE_ENV=production PORT=8080 HOST=0.0.0.0
LABEL org.opencontainers.image.source="https://github.com/ChenChe-n/local-team"
COPY --chown=node:node index.js package.json ./
USER node
EXPOSE 8080
CMD ["node", "index.js"]
