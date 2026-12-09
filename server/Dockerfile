FROM node:22-alpine
WORKDIR /app
ENV NODE_ENV=production PORT=8080 HOST=0.0.0.0
COPY --chown=node:node index.js package.json ./
USER node
EXPOSE 8080
CMD ["node", "index.js"]
