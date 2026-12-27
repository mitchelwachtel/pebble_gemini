module.exports = [
  { type: 'heading', defaultValue: 'Ask Gemini' },
  {
    type: 'section',
    items: [
      {
        type: 'input',
        messageKey: 'API_KEY',
        label: 'Gemini API key',
        description: 'Create one at aistudio.google.com. It stays on your phone.',
        attributes: { type: 'password', autocapitalize: 'off', autocorrect: 'off' }
      },
      {
        type: 'select',
        messageKey: 'MODEL',
        label: 'Model',
        defaultValue: 'gemini-3.5-flash-lite',
        options: [
          { label: '3.5 Flash-Lite (faster, cheaper)', value: 'gemini-3.5-flash-lite' },
          { label: '3.8 Flash (smarter)', value: 'gemini-3.8-flash' }
        ]
      },
      {
        type: 'toggle',
        messageKey: 'SEARCH',
        label: 'Use Google Search',
        description: 'For current events. Needs billing enabled on your API key (not in the free tier).',
        defaultValue: false
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
